// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/neuralplus.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

using namespace neuralplus::models::anthropic;
using namespace neuralplus::models::gemini;
using namespace neuralplus::models::openai;
using namespace std;
using namespace neuralplus;

namespace {

void require(bool condition, const string& message) {
    if (!condition) {
        throw runtime_error(message);
    }
}

void require_common(const ModelDescriptor& model,
                    Provider provider,
                    const string& id,
                    size_t context_window) {
    require(model.provider == provider, id + " provider");
    require(model.id == id, id + " id");
    require(!model.display_name.empty(), id + " display name");
    require(model.context_window == context_window, id + " context window");
    require(!model.max_output_tokens.has_value(),
            id + " does not turn a provider ceiling into a call default");
    require(model.capabilities.text_input, id + " text input");
    require(model.capabilities.text_output, id + " text output");
    require(model.capabilities.image_input, id + " image input");
    require(model.capabilities.tools, id + " tools");
    require(model.capabilities.parallel_tool_calls,
            id + " parallel tool calls");
    require(model.provider_options.is_object(), id + " provider options");
}

void test_current_models() {
    require_common(gpt_6_2_astra().model, Provider::openai, "gpt-6.2-astra", 1050000U);
    require_common(gpt_6_2_sol().model, Provider::openai, "gpt-6.2-sol", 1050000U);
    require_common(gpt_6_1_terra().model, Provider::openai, "gpt-6.1-terra", 1050000U);
    require_common(gpt_6_luna().model, Provider::openai, "gpt-6-luna", 1050000U);
    require_common(claude_fable_5_2().model, Provider::anthropic, "claude-fable-5-2", 1000000U);
    require_common(claude_opus_5_5().model, Provider::anthropic, "claude-opus-5-5", 1000000U);
    require_common(claude_sonnet_5_5().model, Provider::anthropic, "claude-sonnet-5-5", 1000000U);
    require_common(claude_haiku_5_5().model, Provider::anthropic, "claude-haiku-5-5", 1000000U);
    const auto carbon = gemini_4_carbon();
    const auto neon = gemini_4_neon();
    const auto hydrogen = gemini_4_hydrogen();
    require_common(carbon.model, Provider::gemini, "gemini-4-carbon", 1048576U);
    require_common(neon.model, Provider::gemini, "gemini-4-neon", 1048576U);
    require_common(hydrogen.model, Provider::gemini, "gemini-4-hydrogen", 1048576U);
    for (const GeminiConfig* config : {&carbon, &neon, &hydrogen}) {
        require(config->model.capabilities.audio_input && config->model.capabilities.file_input,
                config->model.id + " multimodal input");
    }
}

void test_current_model_multimodal_fixtures() {
    auto transport = make_shared<MockHttpTransport>([](const HttpRequest& request) {
        const auto body = JsonValue::parse(request.body);
        if (request.url.find("openai.com") != string::npos) {
            require(body.at("model") == "gpt-6.2-sol", "current OpenAI model request");
            const auto& parts = body.at("input").at(0).at("content");
            require(parts.at(1).at("image_url") == "data:image/png;base64,AQI=", "current OpenAI image");
            require(parts.at(2).at("file_data") == "data:application/pdf;base64,AwQ=", "current OpenAI PDF");
            return HttpResponse{200, {}, JsonValue{{"status", "completed"}, {"output", JsonValue::array({{
                {"type", "message"}, {"content", JsonValue::array({{{"type", "output_text"}, {"text", "ok"}}})}}})}}.dump()};
        }
        if (request.url.find("anthropic.com") != string::npos) {
            require(body.at("model") == "claude-opus-5-5", "current Anthropic model request");
            const auto& parts = body.at("messages").at(0).at("content");
            require(parts.at(1).at("source").at("media_type") == "image/png", "current Claude image");
            require(parts.at(2).at("source").at("media_type") == "application/pdf", "current Claude PDF");
            require(parts.at(1).at("source").at("data") == "AQI=", "current Claude image bytes");
            require(parts.at(2).at("source").at("data") == "AwQ=", "current Claude PDF bytes");
            return HttpResponse{200, {}, JsonValue{{"stop_reason", "end_turn"},
                {"content", JsonValue::array({{{"type", "text"}, {"text", "ok"}}})}}.dump()};
        }
        require(request.url.find("gemini-4-hydrogen") != string::npos, "current Gemini model request");
        const auto& parts = body.at("contents").at(0).at("parts");
        require(parts.at(1).at("inlineData").at("mimeType") == "image/png", "current Gemini image");
        require(parts.at(2).at("inlineData").at("mimeType") == "audio/mpeg", "current Gemini audio");
        require(parts.at(3).at("inlineData").at("mimeType") == "application/pdf", "current Gemini PDF");
        require(parts.at(1).at("inlineData").at("data") == "AQI=", "current Gemini image bytes");
        require(parts.at(2).at("inlineData").at("data") == "BQY=", "current Gemini audio bytes");
        require(parts.at(3).at("inlineData").at("data") == "AwQ=", "current Gemini PDF bytes");
        return HttpResponse{200, {}, JsonValue{{"candidates", JsonValue::array({{{"finishReason", "STOP"},
            {"content", {{"parts", JsonValue::array({{{"text", "ok"}}})}}}}})}}.dump()};
    });
    ClientOptions options; options.transport = transport;
    auto openai = gpt_6_2_sol(); openai.api_key = "secret";
    auto anthropic = claude_opus_5_5(); anthropic.api_key = "secret";
    auto gemini = gemini_4_hydrogen(); gemini.api_key = "secret";
    OpenAIClient a(std::move(openai), options);
    AnthropicClient b(std::move(anthropic), options);
    GeminiClient c(std::move(gemini), options);
    const auto common = Message::user({Content::text("Inspect"), Content::image_bytes({1, 2}, "image/png"),
        Content::file_bytes({3, 4}, "application/pdf", "example.pdf")});
    require(a.generate(common).message.text() == "ok", "OpenAI current fixture response");
    require(b.generate(common).message.text() == "ok", "Anthropic current fixture response");
    const auto media = Message::user({Content::text("Inspect"), Content::image_bytes({1, 2}, "image/png"),
        Content::audio_bytes({5, 6}, "audio/mpeg"), Content::file_bytes({3, 4}, "application/pdf", "example.pdf")});
    require(c.generate(media).message.text() == "ok", "Gemini current fixture response");
}

void test_openai_models() {
    ModelCapabilities text_only;
    text_only = ModelCapabilities{};
    require(text_only.text_input,
            "reset model capabilities preserve text input");
    require(text_only.text_output,
            "reset model capabilities preserve text output");

    const OpenAIConfig sol = gpt_5_6_sol();
    require_common(sol.model,
                   Provider::openai,
                   "gpt-5.6-sol",
                   1050000U);
    require(sol.model.capabilities.file_input, "GPT-5.6 Sol file input");
    require(!sol.api_key.has_value(), "GPT-5.6 Sol key remains unset");

    const OpenAIConfig terra = gpt_5_6_terra();
    require_common(terra.model,
                   Provider::openai,
                   "gpt-5.6-terra",
                   1050000U);

    const OpenAIConfig luna = gpt_5_6_luna();
    require_common(luna.model,
                   Provider::openai,
                   "gpt-5.6-luna",
                   1050000U);
}

void test_anthropic_models() {
    const AnthropicConfig fable =
        claude_fable_5();
    require_common(fable.model,
                   Provider::anthropic,
                   "claude-fable-5",
                   1000000U);
    require(fable.model.capabilities.file_input,
            "Claude Fable 5 file input");
    require(fable.default_max_output_tokens == 1024U,
            "Claude safe default output remains bounded");

    const AnthropicConfig opus =
        claude_opus_4_8();
    require_common(opus.model,
                   Provider::anthropic,
                   "claude-opus-4-8",
                   1000000U);

    const AnthropicConfig sonnet =
        claude_sonnet_5();
    require_common(sonnet.model,
                   Provider::anthropic,
                   "claude-sonnet-5",
                   1000000U);

    const AnthropicConfig haiku =
        claude_haiku_4_5();
    require_common(haiku.model,
                   Provider::anthropic,
                   "claude-haiku-4-5-20251001",
                   200000U);
}

void require_gemini(const GeminiConfig& config,
                    const string& id) {
    require_common(config.model,
                   Provider::gemini,
                   id,
                   1048576U);
    require(config.model.capabilities.audio_input,
            id + " audio input");
    require(config.model.capabilities.file_input,
            id + " video, PDF, and file input");
}

void test_gemini_models() {
    require_gemini(gemini_3_6_flash(),
                   "gemini-3.6-flash");
    require_gemini(gemini_3_5_flash(),
                   "gemini-3.5-flash");
    require_gemini(gemini_3_5_flash_lite(),
                   "gemini-3.5-flash-lite");
    require_gemini(gemini_2_5_pro(),
                   "gemini-2.5-pro");
}

}  // namespace

int main() {
    try {
        test_current_models();
        test_current_model_multimodal_fixtures();
        test_openai_models();
        test_anthropic_models();
        test_gemini_models();
        cout << "model tests passed\n";
        return EXIT_SUCCESS;
    } catch (const exception& error) {
        cerr << "model test failure: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
