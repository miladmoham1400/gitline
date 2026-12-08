# Model connectivity

Open **Commands → Preferences → Model connectivity**. This feature is opt-in on post-v1.0 development builds. The application starts with model access off. Each repository also starts with **Never Send** on. Linked worktrees share the policy through their common Git directory.

## Configure an endpoint

1. Start a local runtime that supports the OpenAI-compatible Chat Completions API, or choose an HTTPS gateway that you trust. For a local Ollama server, use `http://127.0.0.1:11434/v1` and enter an already installed model's exact name. `qwen2.5-coder:1.5b` is the documented local reference for evaluation. The model and runtime are installed separately. [Reference model](https://ollama.com/library/qwen2.5-coder:1.5b)
2. Turn model access on and save the endpoint and model. The base URL accepts HTTPS or HTTP on literal loopback. Localhost is normalized to IPv4 loopback. The app appends `/chat/completions`.
3. If the endpoint requires authentication, enable **Use saved API key**, save settings, and then save the API key for that endpoint. Keys are stored in the OS keychain and scoped to the complete endpoint. Use **Remove saved key** to delete it. If the keychain is unavailable, authenticated requests stop.
4. To permit a test for the open repository, turn off **Never Send**. Select **Preview test request**, review the full destination and JSON body, and select **Send reviewed request**. The test only sends a fixed short prompt and the configured model name. The app displays the returned message as plain text.

No model calls occur on startup, configuration changes, repository navigation, preview, or keychain writes. Confirmation is single-use and bound to the reviewed URL and exact JSON bytes. Changing repository tabs or settings cancels a preview. Cancel closes an in-flight connection, but data already delivered to a server cannot be recalled. The app does not follow redirects, use a proxy for model requests, or retry a submission. HTTPS requires certificate validation. On Linux, requests use system curl asynchronously, with keys and bodies passed over standard input. Requests time out after about 20 seconds. The application does not persist previews or responses.

Use **Never Send** to block the repository before confirming any request. Use the independent application setting to disable all model requests. Saved settings contain the endpoint and model name. Keep secrets in the key field and out of the endpoint URL or model name.

The test request establishes connectivity. Git workflow requests use the same review controls.

## Verify

`build/bin/gitlane-core-test modelRequestsRequireExactReviewAndRepositoryConsent` starts a loopback mock server, checks that the preview exactly matches the wire body, exercises disabled access and the repository block, and verifies that a redirect does not issue another request. With `GITLANE_TEST_MODEL_KEYCHAIN=1` in a disposable, unlocked OS keychain session, the same fixture also checks key storage, endpoint isolation, and deletion.

[Ollama compatibility documentation](https://docs.ollama.com/api/openai-compatibility) · [Chat Completions API reference](https://developers.openai.com/api/reference/resources/chat)

## Model-assisted Git workflows

Choose a contextual action after enabling model access and allowing the repository to send.

| Action | Where to start | Context sent after review | What acceptance does |
| --- | --- | --- | --- |
| Draft a commit message | Working changes → Draft with model | Staged diff | Fills the editable commit draft. |
| Explain a commit | Commit details → actions → Explain with model | Selected commit message and patch | Displays a read-only explanation. |
| Draft a pull request description | GitHub or GitLab request composer → Draft with model | Diff from the merge base to the selected head | Fills the editable description. |
| Suggest a commit split | Split commit → Suggest split with model | Eligible paths and selected commit patch | Populates the file selection and both messages. |
| Get conflict guidance | Conflict editor → Ask model | Selected text conflict's base, ours, and theirs | Keeps read-only guidance beside the conflict. |

The branch comparison uses local refs and can use existing remote-tracking refs. It does not fetch. A model endpoint used for splitting must support Chat Completions JSON-schema responses. The application rejects duplicate, unknown, empty, or all-file selections and invalid messages before applying a split suggestion.

The first confirmation sends the exact reviewed JSON to the configured endpoint. Use **Use suggestion** or **Keep guidance** separately once a reply arrives. Review the editable fields before using the existing commit, split, or request-publication controls. These workflows do not generate or publish review comments.

Git context is limited to 32 KiB and the exact encoded payload to 64 KiB. Large or unsupported contexts report an error before a model request starts. **Cancel** discards the preview or result and closes an in-flight connection.

### Repeat the offline check

Run a Chat Completions server on loopback with an already downloaded model and the alias `offline-smollm2`. Disable external networking for both the app test and the model server, leaving loopback available. Set `GITLANE_OFFLINE_MODEL_URL` to the server's base URL and run `build/bin/gitlane-core-test preparesBoundedModelWorkflowsFromLocalGit`. The fixture sends synthetic Git content for all five workflows and validates the generated split against the eligible paths.

The Linux acceptance run used llama.cpp 8681 and the SmolLM2 135M Instruct Q4_K_M model inside a network namespace with only loopback and no default route. The model and runtime were staged outside the application package. [SmolLM2 model](https://huggingface.co/HuggingFaceTB/SmolLM2-135M-Instruct) · [GGUF conversion used in the test](https://huggingface.co/alejandro-du/SmolLM2-135M-Instruct-Q4_K_M-GGUF)
