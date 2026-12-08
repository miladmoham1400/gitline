# Model connectivity

Open **Commands → Preferences → Model connectivity**. This feature is opt-in on post-v1.0 development builds. The application starts with model access off. Each repository also starts with **Never Send** on. Linked worktrees share the policy through their common Git directory.

## Configure an endpoint

1. Start a local runtime that supports the OpenAI-compatible Chat Completions API, or choose an HTTPS gateway that you trust. For a local Ollama server, use `http://127.0.0.1:11434/v1` and enter an already installed model's exact name. `qwen2.5-coder:1.5b` is the documented local reference for evaluation. The model and runtime are installed separately. [Reference model](https://ollama.com/library/qwen2.5-coder:1.5b)
2. Turn model access on and save the endpoint and model. The base URL accepts HTTPS or HTTP on literal loopback. Localhost is normalized to IPv4 loopback. The app appends `/chat/completions`.
3. If the endpoint requires authentication, enable **Use saved API key**, save settings, and then save the API key for that endpoint. Keys are stored in the OS keychain and scoped to the complete endpoint. Use **Remove saved key** to delete it. If the keychain is unavailable, authenticated requests stop.
4. To permit a test for the open repository, turn off **Never Send**. Select **Preview test request**, review the full destination and JSON body, and select **Send reviewed request**. The test only sends a fixed short prompt and the configured model name. The app displays the returned message as plain text.

No model calls occur on startup, configuration changes, repository navigation, preview, or keychain writes. Confirmation is single-use and bound to the reviewed URL and exact JSON bytes. Changing repository tabs or settings cancels a preview. Cancel closes an in-flight connection, but data already delivered to a server cannot be recalled. The app does not follow redirects, use a proxy for model requests, or retry a submission. HTTPS requires certificate validation. On Linux, requests use system curl asynchronously, with keys and bodies passed over standard input. Requests time out after about 20 seconds. The application does not persist previews or responses.

Use **Never Send** to block the repository before confirming any request. Use the independent application setting to disable all model requests. Saved settings contain the endpoint and model name. Keep secrets in the key field and out of the endpoint URL or model name.

The test request establishes connectivity. Repository prompts and workflow actions belong to GL-028.

## Verify

`build/bin/gitlane-core-test modelRequestsRequireExactReviewAndRepositoryConsent` starts a loopback mock server, checks that the preview exactly matches the wire body, exercises disabled access and the repository block, and verifies that a redirect does not issue another request. With `GITLANE_TEST_MODEL_KEYCHAIN=1` in a disposable, unlocked OS keychain session, the same fixture also checks key storage, endpoint isolation, and deletion.

[Ollama compatibility documentation](https://docs.ollama.com/api/openai-compatibility) · [Chat Completions API reference](https://developers.openai.com/api/reference/resources/chat)
