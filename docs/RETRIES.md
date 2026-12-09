<!--
Copyright 2026 Aniket Kulkarni and the NeuralPlus contributors
SPDX-License-Identifier: Apache-2.0
-->

# Retry and rate-limit policy

The built-in providers make one HTTP attempt by default. Applications may opt
in to retries by wrapping the transport supplied through `ClientOptions`:

```cpp
#include <neuralplus/neuralplus.hpp>

#include <chrono>
#include <memory>

neuralplus::OpenAIConfig config("your-model-id");
neuralplus::RetryPolicy retry_policy;
retry_policy.max_attempts = 3;
retry_policy.initial_delay = std::chrono::milliseconds{250};
retry_policy.max_delay = std::chrono::seconds{30};
neuralplus::ClientOptions options;
options.transport = std::make_shared<neuralplus::RetryHttpTransport>(
    neuralplus::make_default_http_transport(), retry_policy);
auto client = neuralplus::make_client(config, options);
```

An application with a custom transport can wrap that transport instead of the
default one. The `ClientOptions` layout remains compatible with version 0.2.0.

The limit includes the first attempt. HTTP 408, 429, 500, 502, 503, and 504 and,
when enabled, transport failures are eligible. Other statuses return immediately.
Backoff grows exponentially and is randomized by default. The `Retry-After`
header is honored for either seconds or an HTTP date; if it exceeds the
configured maximum delay, the response is returned without another attempt.

A provider may have accepted a request even when the connection failed or the
response was a server error. Retrying a generation POST can therefore duplicate
work or charges. Opt in only when the application's reconciliation and budget
can tolerate that possibility. Tool callbacks are not retried by this policy.
