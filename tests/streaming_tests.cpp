// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/neuralplus.hpp"

#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;
using namespace neuralplus;

namespace {

void require(bool value, const string& message) {
    if (!value) throw runtime_error(message);
}

string event(const JsonValue& value) { return "data: " + value.dump() + "\r\n\r\n"; }

HttpResponse stream_chunks(const HttpRequest& request, const string& body) {
    require(static_cast<bool>(request.on_body), "transport received stream callback");
    for (size_t index = 0; index < body.size(); index += 3) {
        request.on_body(string_view(body).substr(index, 3));
    }
    return HttpResponse{200, {}, body};
}

void test_openai_stream_and_redaction() {
    string received;
    bool callback_during_send = false;
    const string first = event({{"type", "response.output_text.delta"}, {"delta", "Hello test-secret"}});
    const JsonValue complete = {
        {"id", "response-1"}, {"model", "gpt-test"}, {"status", "completed"},
        {"output", JsonValue::array({{{"type", "message"}, {"content", JsonValue::array({
            {{"type", "output_text"}, {"text", "Hello test-secret"}}})}}})}};
    const string rest = event({{"type", "response.completed"}, {"response", complete}});
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        require(JsonValue::parse(request.body).at("stream") == true, "OpenAI stream flag");
        for (size_t i = 0; i < first.size(); i += 3) request.on_body(string_view(first).substr(i, 3));
        // Send enough of the next event to release the redactor's final held bytes.
        request.on_body(string_view(rest).substr(0, 32));
        callback_during_send = !received.empty();
        for (size_t i = 32; i < rest.size(); i += 3) request.on_body(string_view(rest).substr(i, 3));
        return HttpResponse{200, {}, first + rest};
    });
    OpenAIConfig config("gpt-test");
    config.api_key = "test-secret";
    ClientOptions options;
    options.transport = transport;
    OpenAIClient client(std::move(config), options);
    GenerateOptions generation;
    generation.on_text_delta = [&](string_view text) { received += text; };
    const auto response = client.generate("hello", generation);
    require(callback_during_send, "stream callback arrives before transport returns");
    require(received == "Hello [REDACTED]", "stream secrets redacted across chunks");
    require(response.message.text() == received, "stream result matches emitted text");
}

void test_anthropic_stream() {
    const string body =
        event({{"type", "message_start"}, {"message", {{"id", "m1"}, {"model", "claude-test"},
            {"usage", {{"input_tokens", 4}}}}}}) +
        event({{"type", "content_block_start"}, {"index", 0}, {"content_block", {{"type", "text"}, {"text", ""}}}}) +
        event({{"type", "content_block_delta"}, {"index", 0}, {"delta", {{"type", "text_delta"}, {"text", "Hi"}}}}) +
        event({{"type", "content_block_delta"}, {"index", 0}, {"delta", {{"type", "text_delta"}, {"text", "!"}}}}) +
        event({{"type", "content_block_stop"}, {"index", 0}}) +
        event({{"type", "message_delta"}, {"delta", {{"stop_reason", "end_turn"}}}, {"usage", {{"output_tokens", 2}}}}) +
        event({{"type", "message_stop"}});
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        require(JsonValue::parse(request.body).at("stream") == true, "Anthropic stream flag");
        return stream_chunks(request, body);
    });
    AnthropicConfig config("claude-test");
    config.api_key = "secret";
    ClientOptions options; options.transport = transport;
    AnthropicClient client(std::move(config), options);
    string received;
    GenerateOptions generation;
    generation.on_text_delta = [&](string_view text) { received += text; };
    const auto response = client.generate("hello", generation);
    require(received == "Hi!" && response.message.text() == received, "Anthropic text stream");
    require(response.usage.input_tokens == 4 && response.usage.output_tokens == 2,
            "Anthropic streaming usage");
}

void test_gemini_stream() {
    const string body =
        event({{"modelVersion", "gemini-test"}, {"candidates", JsonValue::array({{
            {"content", {{"role", "model"}, {"parts", JsonValue::array({{{"text", "Hi "}}})}}}}})}}) +
        event({{"candidates", JsonValue::array({{{"content", {{"parts", JsonValue::array({{{"text", "there"}}})}}},
            {"finishReason", "STOP"}}})}, {"usageMetadata", {{"promptTokenCount", 2}, {"candidatesTokenCount", 3}}}});
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        require(request.url.find(":streamGenerateContent?alt=sse") != string::npos, "Gemini stream URL");
        return stream_chunks(request, body);
    });
    GeminiConfig config("gemini-test"); config.api_key = "secret";
    ClientOptions options; options.transport = transport;
    GeminiClient client(std::move(config), options);
    string received;
    GenerateOptions generation;
    generation.on_text_delta = [&](string_view text) { received += text; };
    const auto response = client.generate("hello", generation);
    require(received == "Hi there" && response.message.text() == received, "Gemini text stream");
}

void test_compatible_stream() {
    const string body =
        event({{"id", "r1"}, {"model", "local"}, {"choices", JsonValue::array({{
            {"index", 0}, {"delta", {{"role", "assistant"}, {"content", "Hi "}}}}})}}) +
        event({{"choices", JsonValue::array({{{"index", 0}, {"delta", {{"content", "there"}}},
            {"finish_reason", "stop"}}})}}) + "data: [DONE]\n\n";
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        require(JsonValue::parse(request.body).at("stream") == true, "compatible stream flag");
        return stream_chunks(request, body);
    });
    OpenAICompatibleConfig config("local", "http://localhost:8080/v1");
    ClientOptions options; options.transport = transport;
    OpenAICompatibleClient client(std::move(config), options);
    string received;
    GenerateOptions generation;
    generation.on_text_delta = [&](string_view text) { received += text; };
    const auto response = client.generate("hello", generation);
    require(received == "Hi there" && response.message.text() == received, "compatible text stream");
}

void test_streamed_tool_continuation() {
    size_t round = 0;
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        ++round;
        if (round == 1) {
            const string body = event({{"choices", JsonValue::array({{{"index", 0}, {"delta", {
                {"tool_calls", JsonValue::array({{{"index", 0}, {"id", "call1"}, {"type", "function"},
                    {"function", {{"name", "lookup"}, {"arguments", "{"}}}}})}}}}})}}) +
                event({{"choices", JsonValue::array({{{"index", 0}, {"delta", {
                    {"tool_calls", JsonValue::array({{{"index", 0}, {"function", {{"arguments", "}"}}}}})}}},
                    {"finish_reason", "tool_calls"}}})}}) + "data: [DONE]\n\n";
            return stream_chunks(request, body);
        }
        const auto messages = JsonValue::parse(request.body).at("messages");
        require(messages.back().at("role") == "tool", "streamed tool result replayed");
        const string body = event({{"choices", JsonValue::array({{{"index", 0},
            {"delta", {{"content", "done"}}}, {"finish_reason", "stop"}}})}}) + "data: [DONE]\n\n";
        // A custom transport that buffers the response still works.
        return HttpResponse{200, {}, body};
    });
    OpenAICompatibleConfig config("local", "http://localhost:8080/v1");
    config.model.capabilities.tools = true;
    ToolSpec spec; spec.name = "lookup"; spec.description = "Look something up";
    auto tool = make_shared<FunctionTool>(spec, [](ToolContext&, const JsonValue&) {
        return ToolOutput::text("found");
    });
    ClientOptions options; options.transport = transport; options.tools = {tool};
    OpenAICompatibleClient client(std::move(config), options);
    GenerateOptions generation; string received;
    generation.on_text_delta = [&](string_view text) { received += text; };
    const auto result = client.generate("hello", generation);
    require(round == 2 && result.tool_calls == 1 && received == "done" && result.message.text() == "done",
            "streamed tool call continues into next model round");
}

void test_stream_failure_is_not_retried() {
    size_t attempts = 0;
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) -> HttpResponse {
        ++attempts;
        request.on_body(event({{"type", "response.output_text.delta"}, {"delta", "partial"}}));
        throw TransportError("connection dropped");
    });
    OpenAIConfig config("gpt-test"); config.api_key = "secret";
    ClientOptions options; options.transport = transport; options.retry_policy.max_attempts = 3;
    options.retry_policy.initial_delay = chrono::milliseconds{0};
    OpenAIClient client(std::move(config), options);
    GenerateOptions generation; generation.on_text_delta = [](string_view) {};
    bool failed = false;
    try { (void)client.generate("hello", generation); } catch (const TransportError&) { failed = true; }
    require(failed && attempts == 1, "partial streams are never retried");
}

void test_cancel_and_truncated_stream() {
    const string body = event({{"type", "response.output_text.delta"}, {"delta", "one"}}) +
                        event({{"type", "response.output_text.delta"}, {"delta", "two"}});
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest& request) {
        return stream_chunks(request, body);
    });
    OpenAIConfig config("gpt-test"); config.api_key = "secret";
    ClientOptions options; options.transport = transport; options.retry_policy.max_attempts = 3;
    options.retry_policy.initial_delay = chrono::milliseconds{0};
    OpenAIClient client(std::move(config), options);
    GenerateOptions generation; generation.cancellation = make_shared<CancellationToken>();
    generation.on_text_delta = [&](string_view) { generation.cancellation->cancel(); };
    Session session;
    bool cancelled = false;
    try { (void)client.generate(session, "hello", generation); }
    catch (const CancellationError&) { cancelled = true; }
    require(cancelled && transport->requests().size() == 1, "cancelled stream is not retried");
    require(session.messages().size() == 1, "cancelled stream does not append partial assistant message");

    generation.cancellation.reset();
    generation.on_text_delta = [](string_view) {};
    bool rejected = false;
    try { (void)client.generate("hello", generation); }
    catch (const ProviderError&) { rejected = true; }
    require(rejected, "truncated stream rejected");
}

}  // namespace

int main() {
    try {
        test_openai_stream_and_redaction();
        test_anthropic_stream();
        test_gemini_stream();
        test_compatible_stream();
        test_streamed_tool_continuation();
        test_stream_failure_is_not_retried();
        test_cancel_and_truncated_stream();
        cout << "streaming tests passed\n";
    } catch (const exception& error) {
        cerr << "streaming test failure: " << error.what() << '\n';
        return 1;
    }
}
