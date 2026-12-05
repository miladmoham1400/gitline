# GitLab Hosting and Attention

Open **GitLab** in the top bar. The default instance is `https://gitlab.com`. For a self-managed installation, enter its canonical HTTPS base URL and choose **Use instance** before entering a token. The base URL can include a port and an installation path such as `https://git.example.com:8443/code`. GitLane appends `/api/v4`. Enter the custom URL again after restarting GitLane to restore that instance's saved account.

Use a personal access token issued by the selected instance. The GitLab `read_api` scope supports reading where the account has access. Creating a merge request requires the `api` scope and the corresponding project permissions. The OS keychain stores tokens under different keys for each canonical GitLab base URL, apart from the GitHub key. Switching instances clears the old session from memory. Removing a saved token deletes the entry for the current instance.

Open a project by its full namespace and project path, including any subgroups, or by its HTTPS URL. Browse open, closed, and merged requests. Select a request to view its head pipeline, merge status, commit statuses, and read-only review discussions. Issue numbers referenced in an MR description open the associated project issue. The MR form inserts `Refs #number` links and requires confirmation before publishing. Clone uses the normal Git queue and system Git's configured credential helper.

## Attention

Connect either provider, then open **Attention**. Choose **Review requested**, **Assigned to me**, or **Opened by me** to fetch open requests for your account across accessible repositories. The shared list combines the current pages from both providers, sorts by last update, and opens a selected item in its provider panel. Each provider has independent paging and error feedback. GitLab results come from the currently selected instance. Visibility and search coverage depend on the authenticated account and provider.

## TLS and verification

Authenticated requests are constrained to the configured HTTPS host, port, and installation path. Redirects require selecting the canonical endpoint manually. Private certificate authorities must be installed in the host trust store used by Qt Network or system curl. An untrusted certificate or hostname mismatch stops the request. The app does not expose a bypass.

Run the standard Core and Qt Quick checks. The Core suite tests list, create, details, status, discussion decoding, safe project URLs, pagination, and provider-specific attention queries. The Quick suite tests explicit merge request publication and combined list routing at minimum window size. The following Linux check starts an isolated HTTPS fixture with a synthetic token and verifies both successful self-hosted requests and rejection of an untrusted certificate, redirects, and out-of-scope destinations.

    python tests/smoke_gitlab_https.py build/bin/gitlane-core-test

GitLab merge requests and [discussions](https://docs.gitlab.com/api/discussions/) use the [GitLab REST API](https://docs.gitlab.com/api/merge_requests/). GitHub attention uses [GitHub search qualifiers](https://docs.github.com/en/search-github/searching-on-github/searching-issues-and-pull-requests).
