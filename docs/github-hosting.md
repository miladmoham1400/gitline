# GitHub Hosting

Open **GitHub** in the top bar. Enter a GitHub.com repository as `owner/repository`, an HTTPS URL, or a GitHub SSH clone URL. Public browsing can work without credentials, subject to GitHub's unauthenticated rate limit. Configure a personal access token to browse private repositories and create pull requests.

Use a fine-grained personal access token for the selected repositories. Grant **Pull requests** read access for listing, details, and review comments, and read and write access for creating a pull request. Grant **Checks** and **Commit statuses** read access to view both kinds of commit results. GitHub organization rules can require additional approval before the token becomes usable.

GitLane verifies the token through GitHub and saves it with QtKeychain in the OS credential store. Linux supports an active Secret Service or KWallet session. Secret Service uses the optional host `libsecret-1.so.0` runtime. Windows uses Windows Credential Manager and macOS uses the system Keychain. Removing the saved token removes the local entry. Revoke a token separately in GitHub if needed.

Choose **Open** or **Closed**, browse pages, and select a pull request to see details, checks, legacy commit statuses, and read-only inline review comments. Related same-repository issue numbers in the pull request description open in the browser. During creation, the issue field adds `Refs #number` links to the description. Review the repository, branches, title, and description before confirming **Publish pull request**.

Enter a new local destination and choose **Clone** to use repository metadata from GitHub. Cloning goes through GitLane's normal Git queue. Private HTTPS clones use the Git credential helper configured for system Git. The hosting token remains separate from Git credentials.

## Transport and packaging

The provider runs asynchronous HTTPS on a dedicated worker. It uses Qt Network with a compatible TLS backend. When the archived Qt SDK cannot negotiate TLS with the host's supported library, GitLane uses the host's curl at `/usr/bin/curl` or `%SystemRoot%\System32\curl.exe`. Install curl and a working OS trust store where needed. Both transports require certificate validation and TLS 1.2 or newer. Credentials reach curl through its standard input. GitHub requests use the GitHub.com API origin and handle pagination without following server-supplied URLs.

QtKeychain 0.15.0 is a pinned static build. Qt Network and D-Bus are already in the Linux package. The package uses the host's desktop credential service and curl. Local Git features work without either service.

## Verification

Run the standard core, Quick, and repository smoke suites from [AGENTS.md](../AGENTS.md). Mock GitHub responses cover permission and authentication failures, rate limits, valid and unsafe pagination, metadata, pull request creation and details, checks, commit statuses, and inline review comments. The Quick fixture verifies the publication confirmation at minimum window size. The following opt-in test checks TLS and a real public GET without credentials or repository writes.

    GITLANE_TEST_PUBLIC_GITHUB=1 build/bin/gitlane-core-test githubPublicHttpsSmoke

The shared **Attention** list combines open requests from GitHub and the active GitLab instance. See the [GitLab hosting guide](gitlab-hosting.md).
