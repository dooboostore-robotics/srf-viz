# Security Policy

## Supported versions

Only the `main` branch is supported. Security fixes are made on `main`; there are no maintained release branches.

| Version | Supported |
|---|---|
| `main` | Yes |
| anything else | No |

## Reporting a vulnerability

Please report vulnerabilities **privately**, not in public issues, pull requests or discussions.

1. Go to the [Security tab](https://github.com/dooboostore-robotics/srf-viz/security) of this repository.
2. Click **Report a vulnerability** to open a private security advisory
   ([direct link](https://github.com/dooboostore-robotics/srf-viz/security/advisories/new)).
3. Describe the issue, the affected component and version (commit), how to reproduce it, and its impact.

If private reporting is not available, open an issue that asks the maintainers for a private contact —
without any details of the vulnerability — or contact the maintainers through the
[dooboostore-robotics](https://github.com/dooboostore-robotics) GitHub organization.

We will acknowledge the report, keep you informed while we investigate, and credit you in the advisory unless you
prefer otherwise. Please give us a reasonable time to release a fix before disclosing the issue publicly.

Keep in mind that srf robots run real hardware: a vulnerability that allows remote control or code execution
(for example through the peer network or the web viewer) can have physical consequences.

## The web viewer on a network

The web viewer speaks plain HTTP unless it is started with `--https FOLDER` ([docs/web.md](docs/web.md#https)). With HTTPS:

- TLS 1.2 or newer. Plain HTTP on the same port gets a redirect and nothing else. The PIN is asked all the same.
- `server.key` in that folder is the one secret. The viewer refuses to start when other users can read it, and never sends, prints or logs it. Whoever has it can pretend to be this viewer to the phones that trust its `authority.crt`: then remove the profile from the phones and make a new folder.
- The key of the authority is never written. `authority.crt` is public, and is given to anyone who reaches the port (`/certificate`), before the login. Compare its fingerprint before you trust a downloaded one.
