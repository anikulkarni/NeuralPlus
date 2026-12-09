// Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
// SPDX-License-Identifier: Apache-2.0

#include "neuralplus/client.hpp"

#include <iostream>

using namespace std;
using namespace neuralplus;

int main() {
    // This positional initializer was valid in 0.2.0 and set the round limit.
    ClientOptions options{{}, {}, {}, 2};
    if (options.max_model_rounds != 2) {
        cerr << "0.2.0 aggregate initializer changed meaning\n";
        return 1;
    }

    ModelDescriptor model;
    model.provider = Provider::custom;
    model.id = "compatibility-test";
    model.display_name = "Compatibility test";
    int rounds = 0;
    FunctionAIClient client(
        model,
        [&](const AIRequest&) {
            ++rounds;
            AIResponse response(Message::assistant("partial"));
            response.requires_continuation = true;
            return response;
        },
        options);

    try {
        (void)client.generate("hello");
    } catch (const MaxRoundsError&) {
        if (rounds == 2) return 0;
    }
    cerr << "0.2.0 client options did not enforce the expected round limit\n";
    return 1;
}
