// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/neuralplus.hpp"

#include <chrono>
#include <iostream>
#include <memory>

using namespace std;
using namespace std::chrono;
using namespace neuralplus;

int main() {
    int attempts = 0;
    auto transport = make_shared<MockHttpTransport>([&](const HttpRequest&) {
        HttpResponse response;
        if (++attempts == 1) {
            response.status = 429;
            response.headers.push_back({"Retry-After", "0"});
            response.body = R"({"error":{"message":"rate limited"}})";
        } else {
            response.status = 200;
            response.body = R"({"id":"retry-response","choices":[{"message":{"role":"assistant","content":"ok"},"finish_reason":"stop"}]})";
        }
        return response;
    });
    OpenAICompatibleConfig config("local-model", "http://localhost:8080/v1");
    ClientOptions options;
    options.transport = transport;
    OpenAICompatibleClient single_attempt(config, options);
    bool returned_error = false;
    try {
        (void)single_attempt.generate("hello");
    } catch (const ProviderError&) {
        returned_error = true;
    }
    if (!returned_error || attempts != 1) {
        cerr << "the default transport must not retry\n";
        return 1;
    }

    attempts = 0;
    RetryPolicy policy;
    policy.max_attempts = 2;
    policy.initial_delay = milliseconds{0};
    options.transport = make_shared<RetryHttpTransport>(transport, policy);
    OpenAICompatibleClient retried(config, options);
    if (retried.generate("hello").message.text() != "ok" || attempts != 2) {
        cerr << "the injected transport did not retry the provider response\n";
        return 1;
    }
    return 0;
}
