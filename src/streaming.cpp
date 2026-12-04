// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "provider_common.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace std;
using namespace neuralplus;
using namespace neuralplus::provider_detail;

namespace {

class EventStream final {
public:
    EventStream(Provider provider, const GenerateOptions& options,
                const SensitiveValues& sensitive_values)
        : provider_(provider), options_(options), secrets_(sensitive_values) {
        for (const auto& secret : secrets_) max_secret_ = max(max_secret_, secret.size());
    }

    void feed(string_view bytes) {
        pending_.append(bytes.data(), bytes.size());
        redact_and_parse(false);
    }

    JsonValue finish() {
        redact_and_parse(true);
        if (!line_.empty() || !data_.empty()) fail("truncated event stream");
        if (!complete_) fail("event stream ended before completion");
        return body_;
    }

private:
    [[noreturn]] void fail(const char* message) const {
        throw ProviderError(message, provider_, 200, "malformed_stream");
    }

    void redact_and_parse(bool final) {
        string safe;
        size_t index = 0;
        while (index < pending_.size() &&
               (final || pending_.size() - index >= max_secret_)) {
            bool matched = false;
            for (const auto& secret : secrets_) {
                if (!secret.empty() && pending_.compare(index, secret.size(), secret) == 0) {
                    safe += "[REDACTED]";
                    index += secret.size();
                    matched = true;
                    break;
                }
            }
            if (!matched) safe.push_back(pending_[index++]);
        }
        pending_.erase(0, index);
        for (char ch : safe) {
            if (ch != '\n') {
                line_.push_back(ch);
                continue;
            }
            if (!line_.empty() && line_.back() == '\r') line_.pop_back();
            if (line_.empty()) {
                if (!data_.empty()) {
                    if (data_.back() == '\n') data_.pop_back();
                    process(data_);
                    data_.clear();
                }
            } else if (line_.compare(0, 5, "data:") == 0) {
                size_t start = 5;
                if (start < line_.size() && line_[start] == ' ') ++start;
                data_.append(line_, start, string::npos);
                data_.push_back('\n');
            }
            line_.clear();
        }
    }

    void emit(const string& text) const {
        if (!text.empty()) options_.on_text_delta(text);
        if (options_.cancellation && options_.cancellation->cancelled()) {
            throw CancellationError("generation cancelled");
        }
    }

    JsonValue& indexed(JsonValue& array, size_t index) {
        if (index > 10000U) fail("stream index exceeds limit");
        if (!array.is_array()) array = JsonValue::array();
        while (array.size() <= index) array.push_back(JsonValue::object());
        return array[index];
    }

    void process(const string& data) {
        if (data == "[DONE]") {
            if (provider_ == Provider::openai_compatible) complete_ = true;
            return;
        }
        const auto event = JsonValue::parse(data, nullptr, false);
        if (event.is_discarded() || !event.is_object()) fail("invalid stream event");
        try {
            switch (provider_) {
                case Provider::openai: openai(event); break;
                case Provider::anthropic: anthropic(event); break;
                case Provider::gemini: gemini(event); break;
                case Provider::openai_compatible: compatible(event); break;
                default: fail("streaming is unsupported for this provider");
            }
        } catch (const JsonValue::exception&) {
            fail("invalid stream event fields");
        }
    }

    void openai(const JsonValue& event) {
        const string type = event.value("type", "");
        if (type == "response.output_text.delta") {
            emit(event.at("delta").get<string>());
        } else if (type == "response.completed" || type == "response.incomplete") {
            body_ = event.at("response");
            if (!body_.is_object()) fail("invalid completed response");
            complete_ = true;
        } else if (type == "response.failed" || type == "error") {
            fail("provider reported a stream error");
        }
    }

    void anthropic(const JsonValue& event) {
        const string type = event.value("type", "");
        if (type == "message_start") {
            body_ = event.at("message");
            if (!body_.is_object()) fail("invalid message_start");
            body_["content"] = JsonValue::array();
        } else if (type == "content_block_start") {
            const size_t index = event.at("index").get<size_t>();
            auto& block = indexed(body_["content"], index);
            block = event.at("content_block");
            if (!block.is_object()) fail("invalid content block");
            if (block.value("type", "") == "text") emit(block.value("text", ""));
        } else if (type == "content_block_delta") {
            const size_t index = event.at("index").get<size_t>();
            auto& block = indexed(body_["content"], index);
            const auto& delta = event.at("delta");
            const string kind = delta.value("type", "");
            if (kind == "text_delta") {
                const string text = delta.at("text").get<string>();
                block["text"] = block.value("text", "") + text;
                emit(text);
            } else if (kind == "input_json_delta") {
                if (index >= tool_arguments_.size()) tool_arguments_.resize(index + 1);
                tool_arguments_[index] += delta.at("partial_json").get<string>();
            } else if (kind == "thinking_delta") {
                block["thinking"] = block.value("thinking", "") + delta.at("thinking").get<string>();
            } else if (kind == "signature_delta") {
                block["signature"] = block.value("signature", "") + delta.at("signature").get<string>();
            } else if (kind != "citations_delta") {
                fail("unsupported Anthropic stream delta");
            } else {
                if (!block.contains("citations")) block["citations"] = JsonValue::array();
                block["citations"].push_back(delta.at("citation"));
            }
        } else if (type == "content_block_stop") {
            const size_t index = event.at("index").get<size_t>();
            auto& block = indexed(body_["content"], index);
            if (index < tool_arguments_.size() && !tool_arguments_[index].empty()) {
                auto input = JsonValue::parse(tool_arguments_[index], nullptr, false);
                if (!input.is_object()) fail("invalid streamed tool arguments");
                block["input"] = std::move(input);
            }
        } else if (type == "message_delta") {
            const auto& delta = event.at("delta");
            for (auto it = delta.begin(); it != delta.end(); ++it) body_[it.key()] = it.value();
            if (event.contains("usage")) {
                if (!body_.contains("usage")) body_["usage"] = JsonValue::object();
                body_["usage"].update(event.at("usage"));
            }
        } else if (type == "message_stop") {
            complete_ = true;
        } else if (type == "error") {
            fail("provider reported a stream error");
        }
    }

    void gemini(const JsonValue& event) {
        for (const char* key : {"responseId", "modelVersion", "usageMetadata", "promptFeedback"}) {
            if (event.contains(key)) body_[key] = event[key];
        }
        if (!event.contains("candidates")) {
            if (event.contains("promptFeedback")) complete_ = true;
            return;
        }
        const auto& candidates = event.at("candidates");
        if (!candidates.is_array() || candidates.empty() || !candidates.front().is_object()) {
            fail("invalid Gemini stream candidates");
        }
        const auto& candidate = candidates.front();
        auto& target = indexed(body_["candidates"], 0);
        for (auto it = candidate.begin(); it != candidate.end(); ++it) {
            if (it.key() != "content") target[it.key()] = it.value();
        }
        if (candidate.contains("content")) {
            const auto& content = candidate.at("content");
            if (!content.is_object()) fail("invalid Gemini stream content");
            auto& target_content = target["content"];
            if (!target_content.is_object()) target_content = JsonValue::object();
            if (content.contains("role")) target_content["role"] = content["role"];
            if (content.contains("parts")) {
                if (!content["parts"].is_array()) fail("invalid Gemini stream parts");
                if (!target_content.contains("parts")) target_content["parts"] = JsonValue::array();
                for (const auto& part : content["parts"]) {
                    target_content["parts"].push_back(part);
                    if (part.is_object() && part.contains("text") && !part.value("thought", false)) {
                        emit(part.at("text").get<string>());
                    }
                }
            }
        }
        if (candidate.contains("finishReason") && !candidate["finishReason"].is_null()) complete_ = true;
    }

    void compatible(const JsonValue& event) {
        for (const char* key : {"id", "model", "usage"}) {
            if (event.contains(key) && !event[key].is_null()) body_[key] = event[key];
        }
        if (event.contains("error")) fail("provider reported a stream error");
        if (!event.contains("choices")) return;
        if (!event["choices"].is_array()) fail("invalid streamed choices");
        for (const auto& choice : event["choices"]) {
            if (choice.value("index", 0) != 0) continue;
            auto& target = indexed(body_["choices"], 0);
            auto& message = target["message"];
            if (!message.is_object()) message = JsonValue{{"role", "assistant"}, {"content", ""}};
            if (choice.contains("finish_reason") && !choice["finish_reason"].is_null()) {
                target["finish_reason"] = choice["finish_reason"];
            }
            if (!choice.contains("delta")) continue;
            const auto& delta = choice["delta"];
            if (!delta.is_object()) fail("invalid streamed choice delta");
            if (delta.contains("content") && !delta["content"].is_null()) {
                const string text = delta["content"].get<string>();
                message["content"] = message.value("content", "") + text;
                emit(text);
            }
            if (delta.contains("tool_calls")) {
                if (!delta["tool_calls"].is_array()) fail("invalid streamed tool calls");
                for (const auto& part : delta["tool_calls"]) {
                    const auto index = part.at("index").get<size_t>();
                    auto& call = indexed(message["tool_calls"], index);
                    for (const char* key : {"id", "type"}) {
                        if (part.contains(key) && !part[key].is_null()) call[key] = part[key];
                    }
                    if (part.contains("function")) {
                        auto& function = call["function"];
                        if (!function.is_object()) function = JsonValue::object();
                        const auto& fragment = part["function"];
                        for (const char* key : {"name", "arguments"}) {
                            if (fragment.contains(key) && fragment[key].is_string()) {
                                function[key] = function.value(key, "") + fragment[key].get<string>();
                            }
                        }
                    }
                }
            }
            if (delta.contains("function_call")) {
                auto& function = message["function_call"];
                if (!function.is_object()) function = JsonValue::object();
                for (const char* key : {"name", "arguments"}) {
                    if (delta["function_call"].contains(key)) {
                        function[key] = function.value(key, "") + delta["function_call"][key].get<string>();
                    }
                }
            }
        }
    }

    Provider provider_;
    const GenerateOptions& options_;
    SensitiveValues secrets_;
    size_t max_secret_{1};
    string pending_;
    string line_;
    string data_;
    JsonValue body_ = JsonValue::object();
    vector<string> tool_arguments_;
    bool complete_{false};
};

}  // namespace

HttpResponse neuralplus::provider_detail::send_provider_request(
    HttpTransport& transport, HttpRequest request, Provider provider,
    const GenerateOptions& options, const SensitiveValues& sensitive_values) {
    if (!options.on_text_delta) return transport.send(request);
    EventStream stream(provider, options, sensitive_values);
    bool received = false;
    request.on_body = [&](string_view bytes) {
        received = true;
        stream.feed(bytes);
    };
    HttpResponse response = transport.send(request);
    if (successful_status(response.status)) {
        if (!received) stream.feed(response.body);
        response.body = stream.finish().dump();
    }
    return response;
}
