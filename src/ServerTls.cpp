/*
 _________________________________________________________________________________
|             _          _     _   _        ___                                   |
|            | |        | |   | | | |      |__ \                                  |
|    ___ _ __| |_   __  | |__ | |_| |_ _ __   ) |   __ ___  _ __ ___  _ __ ___    |
|   / _ \ '__| __| |__| | '_ \| __| __| '_ \ / /  / __/ _ \| '_ ` _ \| '_ ` _ \   |
|  |  __/ |  | |_       | | | | |_| |_| |_) / /_ | (_| (_) | | | | | | | | | | |  |
|   \___|_|   \__|      |_| |_|\__|\__| .__/____| \___\___/|_| |_| |_|_| |_| |_|  |
|                                     | |                                         |
|                                     |_|                                         |
|_________________________________________________________________________________|

 HTTP/2 COMM LIBRARY C++ Based in @tatsuhiro-t nghttp2 library (https://github.com/nghttp2/nghttp2)
 Version 0.0.z
 https://github.com/testillano/http2comm

Licensed under the MIT License <http://opensource.org/licenses/MIT>.
SPDX-License-Identifier: MIT
Copyright (c) 2021 Eduardo Ramos

Permission is hereby  granted, free of charge, to any  person obtaining a copy
of this software and associated  documentation files (the "Software"), to deal
in the Software  without restriction, including without  limitation the rights
to  use, copy,  modify, merge,  publish, distribute,  sublicense, and/or  sell
copies  of  the Software,  and  to  permit persons  to  whom  the Software  is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE  IS PROVIDED "AS  IS", WITHOUT WARRANTY  OF ANY KIND,  EXPRESS OR
IMPLIED,  INCLUDING BUT  NOT  LIMITED TO  THE  WARRANTIES OF  MERCHANTABILITY,
FITNESS FOR  A PARTICULAR PURPOSE AND  NONINFRINGEMENT. IN NO EVENT  SHALL THE
AUTHORS  OR COPYRIGHT  HOLDERS  BE  LIABLE FOR  ANY  CLAIM,  DAMAGES OR  OTHER
LIABILITY, WHETHER IN AN ACTION OF  CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE  OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include <nghttp2/asio_http2_server.h>

#include <ert/http2comm/ServerTls.hpp>

namespace ert
{
namespace http2comm
{

void configureServerTlsContext(boost::asio::ssl::context &ctx, const std::string &key, const std::string &cert,
                               const std::string &keyPassword, const std::string &clientCaFile)
{
    if (!keyPassword.empty())
    {
        ctx.set_password_callback([keyPassword](std::size_t, boost::asio::ssl::context_base::password_purpose)
        {
            return keyPassword;
        });
    }

    ctx.use_private_key_file(key, boost::asio::ssl::context::pem);
    ctx.use_certificate_chain_file(cert);

    boost::system::error_code ec;
    nghttp2::asio_http2::server::configure_tls_context_easy(ec, ctx); // ALPN, ciphers, options (verify mode untouched)

    if (clientCaFile.empty())
    {
        ctx.set_verify_mode(boost::asio::ssl::verify_none);
        return;
    }

    ctx.load_verify_file(clientCaFile);
    ctx.set_verify_mode(boost::asio::ssl::verify_peer | boost::asio::ssl::verify_fail_if_no_peer_cert);
    // A server that verifies clients needs a session id context, or OpenSSL
    // refuses resumed sessions ("session id context uninitialized").
    static const unsigned char sessionIdContext[] = "ert_http2comm";
    SSL_CTX_set_session_id_context(ctx.native_handle(), sessionIdContext, sizeof(sessionIdContext) - 1);
}

}
}
