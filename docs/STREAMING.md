<!--
Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
SPDX-License-Identifier: Apache-2.0
-->

# Streaming and cancellation

Provide a text callback in `GenerateOptions` to stream text from OpenAI,
Anthropic, Gemini, or an OpenAI-compatible Chat Completions endpoint:

```cpp
neuralplus::GenerateOptions options;
options.cancellation = std::make_shared<neuralplus::CancellationToken>();
options.on_text_delta = [](std::string_view text) { std::cout << text << std::flush; };
auto response = client->generate(session, "Hello", options);
```

The callback runs synchronously on the calling thread, in provider order, for
each model round. Its `string_view` is valid only for the callback. The final
response includes the complete normalized message, usage, and any tool-loop
results. The built-in transport incrementally decodes server-sent events;
custom transports can call `HttpRequest::on_body` as bytes arrive or return a
complete response body for buffered decoding. Credential values are redacted
before text is delivered. Response-size limits continue to apply.

Call `options.cancellation->cancel()` from any thread, or from the callback,
to request cooperative cancellation. A cancelled call throws
`CancellationError`. libcurl checks the token while a request is in flight;
retry backoff also stops promptly. A token is single-use. Cancellation cannot
interrupt a user tool callback already executing; tool results already
executed are recorded before the generation stops. A provider request is never
retried after streamed response bytes have been delivered to the decoder.
