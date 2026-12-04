// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/transport.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <charconv>
#include <exception>
#include <limits>
#include <random>
#include <stdexcept>
#include <thread>
#include <utility>

using namespace std;
using namespace std::chrono;
using namespace neuralplus;

#if defined(_WIN32) && LIBCURL_VERSION_NUM < 0x075400
#error "NeuralPlus requires libcurl 7.84.0 or newer on Windows"
#endif

namespace {

unsigned char ascii_lower(unsigned char character) noexcept {
    if (character >= static_cast<unsigned char>('A') &&
        character <= static_cast<unsigned char>('Z')) {
        return static_cast<unsigned char>(
            character - static_cast<unsigned char>('A') +
            static_cast<unsigned char>('a'));
    }
    return character;
}

class CurlGlobal final {
public:
    CurlGlobal() noexcept
        : result(curl_global_init(CURL_GLOBAL_DEFAULT)) {}

    CurlGlobal(const CurlGlobal&) = delete;
    CurlGlobal& operator=(const CurlGlobal&) = delete;

    CURLcode result;
};

#if !defined(_WIN32)
// A namespace-scope object initializes libcurl before main(), including on
// distributions whose pre-7.84 libcurl global API is not thread-safe. This is
// the pattern recommended for a C++ module:
// https://curl.se/libcurl/c/libcurl.html#global-constants
CurlGlobal eager_curl_global;
#endif

CurlGlobal& curl_global() {
#if !defined(_WIN32)
    return eager_curl_global;
#else
    // Windows forbids doing this work under the DLL loader lock. Supported
    // Windows builds therefore require libcurl 7.84 or newer, whose global
    // initialization is thread-safe.
    static CurlGlobal global;
    return global;
#endif
}

struct CurlHandle final {
    CurlHandle() = default;

    CURL* value{curl_easy_init()};

    ~CurlHandle() {
        if (value != nullptr) {
            curl_easy_cleanup(value);
        }
    }

    CurlHandle(const CurlHandle&) = delete;
    CurlHandle& operator=(const CurlHandle&) = delete;
};

struct CurlHeaders final {
    CurlHeaders() = default;

    curl_slist* value{nullptr};

    ~CurlHeaders() {
        if (value != nullptr) {
            curl_slist_free_all(value);
        }
    }

    CurlHeaders(const CurlHeaders&) = delete;
    CurlHeaders& operator=(const CurlHeaders&) = delete;
};

bool ascii_iequals(string_view left, string_view right) {
    if (left.size() != right.size()) {
        return false;
    }
    for (size_t index = 0; index < left.size(); ++index) {
        const auto left_character = static_cast<unsigned char>(left[index]);
        const auto right_character = static_cast<unsigned char>(right[index]);
        if (ascii_lower(left_character) != ascii_lower(right_character)) {
            return false;
        }
    }
    return true;
}

bool is_loopback_http_url(string_view url) {
    constexpr string_view prefix{"http://"};
    if (url.size() < prefix.size() ||
        !ascii_iequals(url.substr(0, prefix.size()), prefix)) {
        return false;
    }

    const size_t authority_begin = prefix.size();
    const size_t authority_end =
        url.find_first_of("/?#", authority_begin);
    const string_view authority =
        url.substr(authority_begin, authority_end - authority_begin);
    if (authority.empty() ||
        authority.find('@') != string_view::npos) {
        return false;
    }

    string_view host;
    if (authority.front() == '[') {
        const size_t close = authority.find(']');
        if (close == string_view::npos) {
            return false;
        }
        host = authority.substr(1U, close - 1U);
    } else {
        host = authority.substr(0, authority.find(':'));
    }
    return ascii_iequals(host, "localhost") ||
           host == "127.0.0.1" ||
           host == "::1";
}

string trim_ascii(string value) {
    const auto is_space = [](unsigned char character) {
        return character == ' ' || character == '\t' ||
               character == '\r' || character == '\n' ||
               character == '\f' || character == '\v';
    };
    const auto begin = find_if_not(value.begin(), value.end(), is_space);
    const auto end = find_if_not(value.rbegin(), value.rend(), is_space).base();
    if (begin >= end) {
        return {};
    }
    return string(begin, end);
}

bool valid_header_name(string_view name) {
    if (name.empty()) {
        return false;
    }
    return all_of(
        name.begin(), name.end(), [](unsigned char character) {
            const bool ascii_alphanumeric =
                (character >= 'A' && character <= 'Z') ||
                (character >= 'a' && character <= 'z') ||
                (character >= '0' && character <= '9');
            return ascii_alphanumeric ||
                   character == '!' || character == '#' ||
                   character == '$' || character == '%' ||
                   character == '&' || character == '\'' ||
                   character == '*' || character == '+' ||
                   character == '-' || character == '.' ||
                   character == '^' || character == '_' ||
                   character == '`' || character == '|' ||
                   character == '~';
        });
}

bool valid_header_value(string_view value) {
    return all_of(
        value.begin(), value.end(), [](unsigned char character) {
            return character == '\t' ||
                   (character >= 0x20U && character != 0x7FU);
        });
}

long milliseconds_as_long(milliseconds value,
                          const char* option_name) {
    if (value.count() <= 0) {
        throw ConfigurationError(
            string(option_name) + " must be greater than zero");
    }
    if (value.count() > (numeric_limits<long>::max)()) {
        throw ConfigurationError(string(option_name) + " is too large");
    }
    return static_cast<long>(value.count());
}

void set_option(CURL* handle, CURLoption option, long value) {
    if (curl_easy_setopt(handle, option, value) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }
}

void set_option(CURL* handle, CURLoption option, const char* value) {
    if (curl_easy_setopt(handle, option, value) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }
}

void set_option(CURL* handle, CURLoption option, void* value) {
    if (curl_easy_setopt(handle, option, value) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }
}

struct BodyWriteContext {
    string* body;
    size_t limit;
    const HttpRequest* request;
    int* response_status;
    bool limit_exceeded{false};
    bool write_failed{false};
    exception_ptr callback_error{};
};

struct HeaderWriteContext {
    vector<HttpHeader>* headers;
    size_t limit;
    int* response_status;
    size_t received{0};
    bool limit_exceeded{false};
    bool write_failed{false};
};

void throw_if_cancelled(const shared_ptr<CancellationToken>& token) {
    if (token && token->cancelled()) {
        throw CancellationError("HTTP request cancelled");
    }
}

int curl_progress(void* context, curl_off_t, curl_off_t, curl_off_t, curl_off_t) noexcept {
    const auto* token = static_cast<const CancellationToken*>(context);
    return token != nullptr && token->cancelled() ? 1 : 0;
}

bool retryable_status(int status) noexcept {
    return status == 408 || status == 429 || status == 500 ||
           status == 502 || status == 503 || status == 504;
}

optional<milliseconds> retry_after(const HttpResponse& response) {
    const auto value = response.header("Retry-After");
    if (!value) return nullopt;
    const string trimmed = trim_ascii(*value);
    long long seconds = 0;
    const auto parsed = from_chars(trimmed.data(), trimmed.data() + trimmed.size(), seconds);
    if (parsed.ec == errc{} && parsed.ptr == trimmed.data() + trimmed.size() && seconds >= 0) {
        if (seconds > milliseconds::max().count() / 1000) return milliseconds::max();
        return milliseconds(seconds * 1000);
    }
    const time_t date = curl_getdate(trimmed.c_str(), nullptr);
    if (date == static_cast<time_t>(-1)) return nullopt;
    const auto remaining = system_clock::from_time_t(date) - system_clock::now();
    return remaining <= system_clock::duration::zero()
               ? milliseconds::zero()
               : duration_cast<milliseconds>(remaining);
}

void wait_for_retry(milliseconds delay, const shared_ptr<CancellationToken>& token) {
    while (delay > milliseconds::zero()) {
        throw_if_cancelled(token);
        const auto interval = min(delay, milliseconds{25});
        this_thread::sleep_for(interval);
        delay -= interval;
    }
    throw_if_cancelled(token);
}

optional<size_t> callback_bytes(size_t item_size,
                                          size_t item_count) {
    if (item_size != 0 &&
        item_count >
            (numeric_limits<size_t>::max)() / item_size) {
        return nullopt;
    }
    return item_size * item_count;
}

size_t write_body(char* data,
                       size_t item_size,
                       size_t item_count,
                       void* destination) noexcept {
    auto* context = static_cast<BodyWriteContext*>(destination);
    const auto bytes = callback_bytes(item_size, item_count);
    if (!bytes.has_value() ||
        *bytes > context->limit -
                     (min)(context->body->size(), context->limit)) {
        context->limit_exceeded = true;
        return 0;
    }
    try {
        context->body->append(data, *bytes);
        if (context->request->on_body && *context->response_status >= 200 &&
            *context->response_status < 300) {
            try {
                context->request->on_body(string_view(data, *bytes));
            } catch (...) {
                context->callback_error = current_exception();
                return 0;
            }
        }
    } catch (...) {
        context->write_failed = true;
        return 0;
    }
    return *bytes;
}

size_t write_header(char* data,
                         size_t item_size,
                         size_t item_count,
                         void* destination) noexcept {
    auto* context = static_cast<HeaderWriteContext*>(destination);
    const auto bytes = callback_bytes(item_size, item_count);
    if (!bytes.has_value() ||
        *bytes > context->limit -
                     (min)(context->received, context->limit)) {
        context->limit_exceeded = true;
        return 0;
    }
    context->received += *bytes;

    try {
        // Example: "X-Request-Id: r1\r\n" becomes
        // HttpHeader{"X-Request-Id", "r1"}; "HTTP/1.1 200 OK\r\n" has no
        // colon and is intentionally skipped.
        // https://www.rfc-editor.org/rfc/rfc9110.html#section-5.2
        string line(data, *bytes);
        if (line.compare(0, 5, "HTTP/") == 0) {
            const auto space = line.find(' ');
            int status = 0;
            if (space != string::npos) {
                const char* begin = line.data() + space + 1;
                const char* end = line.data() + line.size();
                if (from_chars(begin, end, status).ec == errc{}) {
                    *context->response_status = status;
                }
            }
        }
        const auto separator = line.find(':');
        if (separator == string::npos) {
            return *bytes;
        }

        context->headers->push_back(
            HttpHeader{trim_ascii(line.substr(0, separator)),
                       trim_ascii(line.substr(separator + 1))});
    } catch (...) {
        context->write_failed = true;
        return 0;
    }
    return *bytes;
}

const char* method_name(HttpMethod method) {
    switch (method) {
        case HttpMethod::get:
            return "GET";
        case HttpMethod::post:
            return "POST";
        case HttpMethod::put:
            return "PUT";
        case HttpMethod::patch:
            return "PATCH";
        case HttpMethod::delete_:
            return "DELETE";
    }
    return "POST";
}

}  // namespace

optional<string> HttpResponse::header(string_view name) const {
    for (const auto& item : headers) {
        if (ascii_iequals(item.name, name)) {
            return item.value;
        }
    }
    return nullopt;
}

HttpTransport::~HttpTransport() = default;

class CurlHttpTransport::Impl final {
public:
    explicit Impl(HttpTransportOptions value) : options(std::move(value)) {
        if (options.connect_timeout.count() <= 0) {
            throw ConfigurationError(
                "connect timeout must be greater than zero");
        }
        if (options.max_response_body_bytes == 0 ||
            options.max_response_header_bytes == 0) {
            throw ConfigurationError(
                "HTTP response size limits must be greater than zero");
        }
        if (curl_global().result != CURLE_OK) {
            throw TransportError("libcurl global initialization failed");
        }
    }

    HttpTransportOptions options;
};

CurlHttpTransport::CurlHttpTransport(HttpTransportOptions options)
    : impl_(make_unique<Impl>(std::move(options))) {}

CurlHttpTransport::~CurlHttpTransport() = default;

HttpResponse CurlHttpTransport::send(const HttpRequest& request) {
    throw_if_cancelled(request.cancellation);
    if (request.url.empty()) {
        throw ConfigurationError("HTTP request URL must not be empty");
    }

    CurlHandle handle;
    if (handle.value == nullptr) {
        throw TransportError("libcurl could not allocate a request handle");
    }

    HttpResponse response;
    int response_status_for_callbacks = 0;
    BodyWriteContext body_context{
        &response.body, impl_->options.max_response_body_bytes,
        &request, &response_status_for_callbacks};
    HeaderWriteContext header_context{
        &response.headers, impl_->options.max_response_header_bytes,
        &response_status_for_callbacks};
    set_option(handle.value, CURLOPT_URL, request.url.c_str());
    set_option(handle.value, CURLOPT_NOSIGNAL, 1L);
    if (request.cancellation) {
        set_option(handle.value, CURLOPT_NOPROGRESS, 0L);
        if (curl_easy_setopt(handle.value, CURLOPT_XFERINFOFUNCTION, &curl_progress) != CURLE_OK) {
            throw TransportError("libcurl request configuration failed");
        }
        set_option(handle.value, CURLOPT_XFERINFODATA, request.cancellation.get());
    }
    set_option(handle.value, CURLOPT_FOLLOWLOCATION, 0L);
#if LIBCURL_VERSION_NUM >= 0x075500
    set_option(handle.value, CURLOPT_PROTOCOLS_STR, "http,https");
    set_option(handle.value, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
    set_option(handle.value, CURLOPT_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
    set_option(handle.value, CURLOPT_REDIR_PROTOCOLS, CURLPROTO_HTTP | CURLPROTO_HTTPS);
#endif
    set_option(handle.value, CURLOPT_CONNECTTIMEOUT_MS,
               milliseconds_as_long(impl_->options.connect_timeout, "connect timeout"));
    set_option(handle.value, CURLOPT_TIMEOUT_MS,
               milliseconds_as_long(request.timeout, "request timeout"));
    set_option(handle.value, CURLOPT_SSL_VERIFYPEER,
               impl_->options.verify_tls ? 1L : 0L);
    set_option(handle.value, CURLOPT_SSL_VERIFYHOST,
               impl_->options.verify_tls ? 2L : 0L);
    if (curl_easy_setopt(handle.value, CURLOPT_WRITEFUNCTION, &write_body) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }
    set_option(handle.value, CURLOPT_WRITEDATA, &body_context);
    if (curl_easy_setopt(handle.value, CURLOPT_HEADERFUNCTION, &write_header) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }
    set_option(handle.value, CURLOPT_HEADERDATA, &header_context);

    if (!impl_->options.user_agent.empty()) {
        set_option(handle.value, CURLOPT_USERAGENT,
                   impl_->options.user_agent.c_str());
    }
    if (!impl_->options.proxy.empty()) {
        set_option(handle.value, CURLOPT_PROXY, impl_->options.proxy.c_str());
    }
    if (is_loopback_http_url(request.url)) {
        // Provider examples permit cleartext HTTP only for loopback services.
        // Bypassing every configured proxy keeps credentials and prompts on
        // the local machine even when HTTP_PROXY/http_proxy is present.
        // https://curl.se/libcurl/c/CURLOPT_NOPROXY.html
        set_option(handle.value, CURLOPT_NOPROXY, "*");
    }

    const char* method = method_name(request.method);
    if (request.method == HttpMethod::get) {
        set_option(handle.value, CURLOPT_HTTPGET, 1L);
    } else if (request.method == HttpMethod::post) {
        set_option(handle.value, CURLOPT_POST, 1L);
    } else {
        set_option(handle.value, CURLOPT_CUSTOMREQUEST, method);
    }

    if (request.method == HttpMethod::get && !request.body.empty()) {
        throw ConfigurationError(
            "HTTP GET requests must not contain a body");
    }
    if (request.method != HttpMethod::get) {
        if (request.body.size() >
            static_cast<size_t>(
                (numeric_limits<curl_off_t>::max)())) {
            throw ConfigurationError("HTTP request body is too large");
        }
        set_option(handle.value, CURLOPT_POSTFIELDS,
                   request.body.data());
        if (curl_easy_setopt(handle.value, CURLOPT_POSTFIELDSIZE_LARGE,
                             static_cast<curl_off_t>(request.body.size())) != CURLE_OK) {
            throw TransportError("libcurl request configuration failed");
        }
    }

    CurlHeaders curl_headers;
    for (const auto& header : request.headers) {
        if (!valid_header_name(header.name) ||
            !valid_header_value(header.value)) {
            throw ConfigurationError("HTTP header contains invalid characters");
        }
        const string serialized = header.name + ": " + header.value;
        curl_slist* next = curl_slist_append(curl_headers.value, serialized.c_str());
        if (next == nullptr) {
            throw TransportError("libcurl could not allocate request headers");
        }
        curl_headers.value = next;
    }
    if (curl_headers.value != nullptr &&
        curl_easy_setopt(handle.value, CURLOPT_HTTPHEADER, curl_headers.value) != CURLE_OK) {
        throw TransportError("libcurl request configuration failed");
    }

    const CURLcode result = curl_easy_perform(handle.value);
    if (body_context.callback_error) rethrow_exception(body_context.callback_error);
    throw_if_cancelled(request.cancellation);
    if (result != CURLE_OK) {
        if (body_context.limit_exceeded ||
            header_context.limit_exceeded) {
            throw TransportError(
                "HTTP response exceeded the configured size limit");
        }
        if (body_context.write_failed ||
            header_context.write_failed) {
            throw TransportError(
                "HTTP response could not be stored");
        }
        // Do not include the URL, headers, body, or provider diagnostic buffer:
        // any of those can contain credentials or user content.
        throw TransportError(string("HTTP request failed: ") +
                             curl_easy_strerror(result));
    }

    long response_status = 0;
    if (curl_easy_getinfo(handle.value, CURLINFO_RESPONSE_CODE,
                          &response_status) != CURLE_OK) {
        throw TransportError("libcurl could not read the HTTP response status");
    }
    response.status = static_cast<int>(response_status);
    return response;
}

shared_ptr<HttpTransport>
neuralplus::make_default_http_transport(HttpTransportOptions options) {
    return make_shared<CurlHttpTransport>(std::move(options));
}

MockHttpTransport::MockHttpTransport(Handler handler)
    : handler_(std::move(handler)) {
    if (!handler_) {
        throw ConfigurationError("mock HTTP transport handler must not be empty");
    }
}

MockHttpTransport::~MockHttpTransport() = default;

HttpResponse MockHttpTransport::send(const HttpRequest& request) {
    throw_if_cancelled(request.cancellation);
    {
        lock_guard<mutex> lock(mutex_);
        requests_.push_back(request);
    }
    auto response = handler_(request);
    throw_if_cancelled(request.cancellation);
    return response;
}

RetryHttpTransport::RetryHttpTransport(shared_ptr<HttpTransport> transport, RetryPolicy policy)
    : transport_(std::move(transport)), policy_(policy) {
    if (!transport_ || policy_.max_attempts == 0 ||
        policy_.initial_delay.count() < 0 || policy_.max_delay.count() < 0 ||
        policy_.initial_delay > policy_.max_delay) {
        throw ConfigurationError("invalid HTTP retry policy or transport");
    }
}

RetryHttpTransport::~RetryHttpTransport() = default;

HttpResponse RetryHttpTransport::send(const HttpRequest& request) {
    milliseconds backoff = policy_.initial_delay;
    for (size_t attempt = 1; ; ++attempt) {
        throw_if_cancelled(request.cancellation);
        optional<milliseconds> server_delay;
        bool delivered_body = false;
        HttpRequest attempt_request = request;
        if (request.on_body) {
            attempt_request.on_body = [&](string_view bytes) {
                delivered_body = true;
                request.on_body(bytes);
            };
        }
        try {
            HttpResponse response = transport_->send(attempt_request);
            if (!retryable_status(response.status) || attempt >= policy_.max_attempts ||
                delivered_body) {
                return response;
            }
            server_delay = retry_after(response);
            // Never retry sooner than a server's requested delay.
            if (server_delay && *server_delay > policy_.max_delay) return response;
        } catch (const TransportError&) {
            if (!policy_.retry_transport_errors || attempt >= policy_.max_attempts ||
                delivered_body) throw;
        }
        auto delay = server_delay.value_or(backoff);
        if (!server_delay && policy_.jitter && delay.count() > 0) {
            thread_local mt19937_64 generator{random_device{}()};
            delay = milliseconds{uniform_int_distribution<long long>(0, delay.count())(generator)};
        }
        wait_for_retry(delay, request.cancellation);
        backoff = backoff > policy_.max_delay / 2 ? policy_.max_delay : backoff * 2;
    }
}

vector<HttpRequest> MockHttpTransport::requests() const {
    lock_guard<mutex> lock(mutex_);
    return requests_;
}

void MockHttpTransport::clear_requests() {
    lock_guard<mutex> lock(mutex_);
    requests_.clear();
}
