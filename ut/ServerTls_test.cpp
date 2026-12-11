/*
 Unit tests for configureServerTlsContext (ServerTls.cpp): the TLS rules of the
 HTTP/2 server, checked with a real handshake on loopback (boost::asio ssl
 streams, no nghttp2 server) and throwaway certificates made by the openssl CLI
 (skipped when it is not available).

 The verdict is taken on the server side: with TLS 1.3 the client may finish
 its handshake before the server rejects its certificate.

 Cases:
   - no client CA: server authentication only (a client without certificate is accepted)
   - client CA (mutual TLS): a client certificate signed by the CA is accepted,
     a client without certificate or signed by another CA is refused
   - a password protected key is loaded with its password
   - a missing CA file throws (the server would otherwise start unprotected)
*/

#include <gtest/gtest.h>

#include <ert/http2comm/ServerTls.hpp>

#include <stdlib.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <memory>
#include <string>
#include <thread>

using ert::http2comm::configureServerTlsContext;
namespace ssl = boost::asio::ssl;
using boost::asio::ip::tcp;

namespace {

enum class Outcome { Accepted, Refused, Timeout };

// Throwaway PKI: a CA, server and client certificates signed by it, a
// self-signed "rogue" client certificate and a password protected server key.
class Pki {
public:
    Pki() {
        char dirTemplate[] = "/tmp/h2comm-tls-XXXXXX";
        const char* dir = ::mkdtemp(dirTemplate);
        if (dir == nullptr) return;
        dir_ = dir;
        ok_ = run("openssl req -x509 -newkey rsa:2048 -nodes -subj /CN=test-ca -days 1 -keyout " + path("ca.key") +
                  " -out " + path("ca.crt")) &&
              signedByCa("server") && signedByCa("client") &&
              run("openssl req -x509 -newkey rsa:2048 -nodes -subj /CN=rogue -days 1 -keyout " + path("rogue.key") +
                  " -out " + path("rogue.crt")) &&
              run("openssl rsa -in " + path("server.key") + " -aes256 -passout pass:1111 -out " +
                  path("server-pw.key"));
    }
    ~Pki() {
        if (!dir_.empty()) std::system(("rm -rf " + dir_).c_str());
    }
    bool ok() const { return ok_; }
    std::string path(const std::string& file) const { return dir_ + "/" + file; }

private:
    static bool run(const std::string& cmd) { return std::system((cmd + " >/dev/null 2>&1").c_str()) == 0; }
    bool signedByCa(const std::string& name) const {
        return run("openssl req -newkey rsa:2048 -nodes -subj /CN=" + name + " -keyout " + path(name + ".key") +
                   " -out " + path(name + ".csr")) &&
               run("openssl x509 -req -in " + path(name + ".csr") + " -CA " + path("ca.crt") + " -CAkey " +
                   path("ca.key") + " -CAcreateserial -days 1 -out " + path(name + ".crt"));
    }
    std::string dir_;
    bool ok_{false};
};

// One handshake against a server context; the client presents 'clientCert'
// (empty: no certificate) and does not verify the server.
Outcome handshake(ssl::context& serverCtx, const Pki& pki, const std::string& clientCert) {
    boost::asio::io_context io;
    tcp::acceptor acceptor(io, {boost::asio::ip::make_address("127.0.0.1"), 0});
    const auto endpoint = acceptor.local_endpoint();

    ssl::context clientCtx(ssl::context::tls_client);
    clientCtx.set_verify_mode(ssl::verify_none);
    if (!clientCert.empty()) {
        clientCtx.use_certificate_chain_file(pki.path(clientCert + ".crt"));
        clientCtx.use_private_key_file(pki.path(clientCert + ".key"), ssl::context::pem);
    }

    ssl::stream<tcp::socket> server(io, serverCtx);
    ssl::stream<tcp::socket> client(io, clientCtx);
    std::atomic<int> outcome{-1};  // -1 pending, else Outcome

    acceptor.async_accept(server.lowest_layer(), [&](const boost::system::error_code& ec) {
        if (ec) return;
        server.async_handshake(ssl::stream_base::server, [&](const boost::system::error_code& hec) {
            outcome = static_cast<int>(hec ? Outcome::Refused : Outcome::Accepted);
        });
    });
    client.lowest_layer().async_connect(endpoint, [&](const boost::system::error_code& ec) {
        if (ec) return;
        client.async_handshake(ssl::stream_base::client, [](const boost::system::error_code&) {});
    });

    std::thread ioThread([&]() { io.run_for(std::chrono::seconds(3)); });
    ioThread.join();
    return outcome < 0 ? Outcome::Timeout : static_cast<Outcome>(outcome.load());
}

}  // namespace

class ServerTls_test : public ::testing::Test {
protected:
    void SetUp() override {
        if (!pki_.ok()) GTEST_SKIP() << "openssl CLI not available";
    }
    Pki pki_;
};

TEST_F(ServerTls_test, ServerAuthOnlyAcceptsClientWithoutCertificate) {
    ssl::context ctx(ssl::context::sslv23);
    configureServerTlsContext(ctx, pki_.path("server.key"), pki_.path("server.crt"), "", "");
    EXPECT_EQ(handshake(ctx, pki_, ""), Outcome::Accepted);
}

TEST_F(ServerTls_test, MutualTlsAcceptsClientSignedByCa) {
    ssl::context ctx(ssl::context::sslv23);
    configureServerTlsContext(ctx, pki_.path("server.key"), pki_.path("server.crt"), "", pki_.path("ca.crt"));
    EXPECT_EQ(handshake(ctx, pki_, "client"), Outcome::Accepted);
}

TEST_F(ServerTls_test, MutualTlsRefusesClientWithoutCertificate) {
    ssl::context ctx(ssl::context::sslv23);
    configureServerTlsContext(ctx, pki_.path("server.key"), pki_.path("server.crt"), "", pki_.path("ca.crt"));
    EXPECT_EQ(handshake(ctx, pki_, ""), Outcome::Refused);
}

TEST_F(ServerTls_test, MutualTlsRefusesClientSignedByAnotherCa) {
    ssl::context ctx(ssl::context::sslv23);
    configureServerTlsContext(ctx, pki_.path("server.key"), pki_.path("server.crt"), "", pki_.path("ca.crt"));
    EXPECT_EQ(handshake(ctx, pki_, "rogue"), Outcome::Refused);
}

TEST_F(ServerTls_test, PasswordProtectedKeyIsLoaded) {
    ssl::context ctx(ssl::context::sslv23);
    configureServerTlsContext(ctx, pki_.path("server-pw.key"), pki_.path("server.crt"), "1111", "");
    EXPECT_EQ(handshake(ctx, pki_, ""), Outcome::Accepted);
}

TEST_F(ServerTls_test, MissingClientCaFileThrows) {
    ssl::context ctx(ssl::context::sslv23);
    EXPECT_THROW(configureServerTlsContext(ctx, pki_.path("server.key"), pki_.path("server.crt"), "",
                                           pki_.path("missing-ca.crt")),
                 boost::system::system_error);
}
