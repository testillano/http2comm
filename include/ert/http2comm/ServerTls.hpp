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

#pragma once

#include <string>

#include <boost/asio/ssl.hpp>

namespace ert
{
namespace http2comm
{

/**
 * Configures a TLS server context for the HTTP/2 server.
 *
 * Loads the private key (with its optional password) and the certificate
 * chain, and applies the nghttp2 server defaults (ALPN h2, ciphers, options).
 * With a client CA file the server also requires and verifies the client
 * certificate (mutual TLS): a client without a certificate signed by that CA
 * fails the handshake. Without it the server only authenticates itself.
 *
 * Kept apart from Http2Server so the handshake rules can be unit tested
 * without a running server.
 *
 * @param ctx TLS context to configure
 * @param key Private key file (PEM)
 * @param cert Certificate chain file (PEM)
 * @param keyPassword Private key password (empty: none)
 * @param clientCaFile CA file (PEM) to verify client certificates (empty: no client verification)
 *
 * @throw boost::system::system_error when a file cannot be loaded
 */
void configureServerTlsContext(boost::asio::ssl::context &ctx, const std::string &key, const std::string &cert,
                               const std::string &keyPassword, const std::string &clientCaFile);

}
}
