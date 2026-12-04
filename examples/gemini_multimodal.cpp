// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "example_support.hpp"

#include <iostream>
#include <utility>

using namespace neuralplus::models::gemini;
using namespace std;
using namespace neuralplus;
using namespace neuralplus_examples;

namespace {

void usage() {
    cout
        << "Gemini image/audio/video/file input using real generateContent\n"
        << "Usage: neuralplus_gemini_multimodal [options]\n"
        << "  --image PATH    Add an inline image\n"
        << "  --audio PATH    Add inline audio\n"
        << "  --video PATH    Add an inline video file\n"
        << "  --file PATH     Add an inline PDF or text file\n"
        << "  --api-key KEY   Override GEMINI_API_KEY/GOOGLE_API_KEY\n"
        << "  --model ID      Override gemini-3.6-flash\n"
        << "  --prompt TEXT   Question about the supplied media\n"
        << "  --help          Show this message\n";
}

void add_file(const Arguments& arguments,
              const string& argument,
              Message::Contents& contents) {
    if (!arguments.has(argument)) {
        return;
    }
    const string path = arguments.require(argument);
    contents.push_back(Content::file_bytes(
        read_bytes(path), media_type(path), filename(path)));
}

}  // namespace

int main(int argc, const char* const* argv) {
    try {
        const Arguments arguments(
            argc,
            argv,
            {"--image",
             "--audio",
             "--video",
             "--file",
             "--api-key",
             "--model",
             "--prompt"});
        if (arguments.help()) {
            usage();
            return 0;
        }
        if (!arguments.has("--image") &&
            !arguments.has("--audio") &&
            !arguments.has("--video") &&
            !arguments.has("--file")) {
            throw invalid_argument(
                "provide --image, --audio, --video, or --file PATH");
        }

        GeminiConfig config =
            arguments.has("--model")
                ? GeminiConfig(arguments.require("--model"))
                : gemini_3_6_flash();
        config.model.capabilities = ModelCapabilities{};
        config.model.capabilities.text_input = true;
        config.model.capabilities.text_output = true;
        config.model.capabilities.image_input =
            arguments.has("--image");
        config.model.capabilities.audio_input =
            arguments.has("--audio");
        config.model.capabilities.file_input =
            arguments.has("--video") || arguments.has("--file");
        apply_api_key(arguments, config.api_key);

        Message::Contents contents;
        contents.push_back(Content::text(arguments.value_or(
            "--prompt", "Describe and summarize the supplied content.")));
        if (arguments.has("--image")) {
            const string path = arguments.require("--image");
            contents.push_back(
                Content::image_bytes(read_bytes(path), media_type(path)));
        }
        if (arguments.has("--audio")) {
            const string path = arguments.require("--audio");
            contents.push_back(
                Content::audio_bytes(read_bytes(path), media_type(path)));
        }
        add_file(arguments, "--video", contents);
        add_file(arguments, "--file", contents);

        auto client = make_client(std::move(config));
        const AIResponse response =
            client->generate(Message::user(std::move(contents)));
        cout << response.message.text() << '\n';
        return 0;
    } catch (const exception& error) {
        return print_exception(error);
    }
}
