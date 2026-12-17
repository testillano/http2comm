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
#include <memory>
#include <atomic>
#include <functional>
#include <future>
#include <shared_mutex>

#include <nghttp2/asio_http2.h>

#include <ert/http2comm/Http2Connection.hpp>
#include <ert/http2comm/MetricsCache.hpp>

#include <ert/metrics/Metrics.hpp>

namespace nghttp2
{
namespace asio_http2
{
namespace client
{
class session;
class request;
}
}
}

namespace boost
{
namespace system
{
class error_code;
}
}

namespace ert
{
namespace http2comm
{

class Http2Connection;

class Http2Client : public std::enable_shared_from_this<Http2Client>
{
    //inner classes
public:

    struct response
    {
        std::string body;
        int statusCode; // -1(initial connection error), -2(request timeout), -3(submit error), -4(http2 stream closed)
        nghttp2::asio_http2::header_map headers;
        std::chrono::microseconds sendingUs;
        std::chrono::microseconds receptionUs;

        std::string asString();
    };

    using ResponseCallback = std::function<void(response)>;

private:
    struct task
    {
        std::string data; //buffer to store a possible temporary data
        std::chrono::microseconds sendingUs;
        std::chrono::microseconds receptionUs;
        std::atomic<bool> cb_invoked = false;
        std::atomic<bool> timed_out = false;
    };

    // Metric names should be in lowercase and separated by underscores (_).
    // Metric names should start with a letter or an underscore (_).
    // Metric names should be descriptive and meaningful for their purpose.
    // Metric names should not be too long or too short.

    // metrics:
    ert::metrics::Metrics *metrics_{};
    std::string source_{};

    // Create counters families for specific situations, and let dynamic labes for unpredictable (status codes) or small sets (method).
    // We could even make combinations with methods (POST, GET, PUT, DELETE, HEAD) but we would manage 5x4=20 families instead of 4:
    ert::metrics::counter_family_t *observed_requests_sents_counter_family_ptr_{};
    ert::metrics::counter_family_t *observed_requests_unsents_counter_family_ptr_{};
    ert::metrics::counter_family_t *observed_responses_received_counter_family_ptr_{};
    ert::metrics::counter_family_t *observed_responses_timedout_counter_family_ptr_{};

    // Idem for gauges:
    ert::metrics::gauge_family_t *responses_delay_seconds_gauge_family_ptr_{};
    ert::metrics::gauge_family_t *sent_messages_size_bytes_gauge_family_ptr_{};
    ert::metrics::gauge_family_t *received_messages_size_bytes_gauge_family_ptr_{};

    // Idem for histograms:
    ert::metrics::histogram_family_t *responses_delay_seconds_histogram_family_ptr_{};
    ert::metrics::histogram_family_t *sent_messages_size_bytes_histogram_family_ptr_{};
    ert::metrics::histogram_family_t *received_messages_size_bytes_histogram_family_ptr_{};
    ert::metrics::bucket_boundaries_t response_delay_seconds_histogram_bucket_boundaries_;
    ert::metrics::bucket_boundaries_t message_size_bytes_histogram_bucket_boundaries_; // both received/sent (simplification)

    // Hot path metric references, resolved once per labels combination (see MetricsCache):
    struct SentMetrics { // labels: source, method
        ert::metrics::counter_t *sentsCounter;
        ert::metrics::gauge_t *sizeGauge;
        ert::metrics::histogram_t *sizeHistogram;
    };
    struct ResponseMetrics { // labels: source, method, status code
        ert::metrics::counter_t *receivedCounter;
        ert::metrics::gauge_t *delayGauge;
        ert::metrics::histogram_t *delayHistogram;
    };
    struct ReceivedSizeMetrics { // labels: source, method, status code
        ert::metrics::gauge_t *sizeGauge;
        ert::metrics::histogram_t *sizeHistogram;
    };
    MetricsCache<SentMetrics> sent_metrics_{};
    MetricsCache<ResponseMetrics> response_metrics_{};
    MetricsCache<ReceivedSizeMetrics> received_size_metrics_{};
    MetricsCache<ert::metrics::counter_t *> unsents_counters_{};
    MetricsCache<ert::metrics::counter_t *> timedout_counters_{};

    std::atomic<std::uint64_t> reception_id_{};
    std::atomic<std::size_t> maximum_request_body_size_{};

    //std::unique_ptr<Http2Connection> connection_;
    std::shared_ptr<Http2Connection> connection_;
    std::string host_;
    std::string port_;
    bool secure_;
    std::shared_timed_mutex mutex_;

    void reconnect();
    std::string getUri(const std::string &path, const std::string &scheme = "" /* http or https by default, but could be forced here */);
    void async_send(const std::string &method,
                    const std::string &path,
                    const std::string &body,
                    const nghttp2::asio_http2::header_map &headers,
                    std::function<void(Http2Client::response)> responseCallback,
                    const std::chrono::milliseconds& requestTimeoutMs);

protected:
    std::string name_{};

public:
    /**
     * Class constructor given host, port and secure connection indicator
     * This inherits from "shared from this", so you may build a shared pointer:
     *   std::shared_ptr<ert::http2comm::Http2Client> client;
     * Any other instantiation will provoke bad weak ptr.
     *
     * @param name class name. It may be used to prefix the family name for every metric managed by
     * the class (counters, gauges, histograms), so consider to provide a compatible metrics name
     * ([a-zA-Z0-9:_]). You may also avoid dynamic names to build predictable grafana dashboards.
     * Dynamic information shall be passed to enableMetrics() to be part of 'source' label. For
     * example, the application generic name (project) and HTTP2 endpoint category would be
     * appropriate class names:
     *
     * - h2agent_traffic_client
     *
     * @param host Endpoint host
     * @param port Endpoint port
     * @param secure Secure connection. False by default
     */
    Http2Client(const std::string &name, const std::string& host, const std::string& port, bool secure = false);

    virtual ~Http2Client() = default; // {};

    /**
    * Enable metrics
    *
    *  @param metrics Optional metrics object to compute counters and histograms
    *  @param responseDelaySecondsHistogramBucketBoundaries Optional bucket boundaries for response delay seconds histogram
    *  @param messageSizeBytesHistogramBucketBoundaries Optional bucket boundaries for message size bytes histogram
    *  @param source Source label for prometheus metrics. If missing, class name will be taken (even being redundant with
    *  family name prefix as will ease metrics filtering anyway). A good source convention could be the process name and
    *  the endpoint identification:
    *
    *  - h2agent[_traffic_client]_myClientToB: optional endpoint category, as it would be deducted from endpoint identifier itself or family name
    *  - h2agent_myClientToA
    *  - h2agentB_myClientToA
    *  - udp_server_h2client[_myClientToA]: optional endpoint identifier as could be inferred from process name, because
    *                                       'udp-server-h2client' application has only one client
    */
    void enableMetrics(ert::metrics::Metrics *metrics,
                       const ert::metrics::bucket_boundaries_t &responseDelaySecondsHistogramBucketBoundaries = {},
                       const ert::metrics::bucket_boundaries_t &messageSizeBytesHistogramBucketBoundaries = {}, const std::string &source = "");

    /**
     * Send request to the server (async)
     *
     * @param method Request method (e.g. POST, GET, PUT, DELETE, HEAD, PATCH, OPTIONS). The body is
     *               not sent for GET, DELETE and HEAD
     * @param path Request uri path including optional query parameters
     * @param body Request body
     * @param headers Request headers
     * @param responseCallback Asynchronous callback to manage response
     *                         Special status codes: -1(initial connection error), -2(request timeout), -3(submit error), -4(http2 stream closed).
     * @param requestTimeoutMs Request timeout, 1 second by default
     * @param sendDelayMs Delay for send operation, no delay by default
     */
    void asyncSend(const std::string &method,
                   const std::string &path,
                   const std::string &body,
                   const nghttp2::asio_http2::header_map &headers,
                   std::function<void(Http2Client::response)> responseCallback,
                   const std::chrono::milliseconds& requestTimeoutMs = std::chrono::milliseconds(1000),
                   const std::chrono::milliseconds& sendDelayMs = std::chrono::milliseconds(0));

    /**
     * Send wrapper for asyncSend() which returns a future, so could be used synchronously
     *
     * @param method Request method (e.g. POST, GET, PUT, DELETE, HEAD, PATCH, OPTIONS). The body is
     *               not sent for GET, DELETE and HEAD
     * @param path Request uri path including optional query parameters
     * @param body Request body
     * @param headers Request headers
     * @param requestTimeoutMs Request timeout, 1 second by default
     * @param sendDelayMs Delay for send operation, no delay by default
     *
     * @return Response structure promise. Special status codes: -1(initial connection error), -2(request timeout), -3(submit error), -4(http2 stream closed).
     */
    Http2Client::response send(const std::string &method,
                               const std::string &path,
                               const std::string &body,
                               const nghttp2::asio_http2::header_map &headers,
                               const std::chrono::milliseconds& requestTimeoutMs = std::chrono::milliseconds(1000),
                               const std::chrono::milliseconds& sendDelayMs = std::chrono::milliseconds(0));

    /*
     * Callback for request send expiration.
     * Default implementation does nothing.
     */
    virtual void responseTimeout() {;}

    /*
     * Check if connection is open
     *
     * @return Boolean with connection open status
     */
    bool isConnected() const;

    /*
     * Gets connection status string
     *
     * @return string with connection status (NotOpen, Open, Closed)
     */
    std::string getConnectionStatus() const;
};

}
}

