# Reporting a security issue

Report privately to the repository owner, Lithium357. If GitHub shows **Security → Report a vulnerability**, use that form. Otherwise, request a confidential channel from the owner through your existing project contact. If you have no private channel, ask for one without sharing technical details. Avoid posting sensitive information in public issues or pull requests.

Include the affected commit or release, operating system, Qt and OpenSSL versions, expected and observed behavior, and a minimal reproduction using synthetic data. Remove real address codes, IPs, credentials, private keys, conversation contents and personal files. Test only on systems and accounts you control.

## Maintainer procedure

1. Acknowledge privately. Assign an owner and record affected versions, impact, prerequisites, and the next update date in a restricted location.
2. Reproduce with synthetic peers. Assess severity, exposure and available mitigations. Coordinate dependency findings with the relevant upstream security team.
3. Prepare a private fix and regression test. Run the applicable checks in AuditTests and preserve the results for each affected platform. Review supported branches and document any unpatched versions.
4. Coordinate disclosure timing and credit with the reporter. Publish affected and fixed versions, upgrade instructions and mitigations when safe. Exclude sensitive data.
5. Verify the released artifacts, notify the reporter, update SelfAudit.md and track follow-up work.

This procedure specifies intended handling. It makes no response-time guarantee or long-term release support commitment.

## Release verification procedure

1. Identify the candidate by full commit SHA and review the diff against the previous release. Check both platform jobs on that SHA. Require a fresh run for any code or dependency change.
2. Follow [AuditTests](AuditTests/README.md) on clean builders. Check the resolved versions, review advisories and retain the target-specific inventory, logs and hashes alongside the candidate. The tracked Linux inventory is a historical example.
3. Use a clean disposable checkout when running Release.cmake directly. It edits the build definition. Review archive contents for unexpected binaries and test material. Exercise the unpacked application on the actual supported OS. Keep test screenshots, generated codes and logs private.
4. Record SHA-256 digests of the final archives. Use a maintainer-controlled signing identity and verify the signature and artifact digest independently before describing a release as signed. Record the expected identity through an authenticated project channel. Never check private signing material into the repository.
5. Restrict publishing to authorized maintainers. Document tested platforms, known issues and fixes in the release notes. Keep security-sensitive changes traceable to a review and update SelfAudit.md. If a release must be withdrawn, notify users of the affected versions and replacement through the same distribution channel.

The audit workflow performs disposable test builds. It has no release publishing or signing step. This procedure does not establish that existing releases were signed or that repository protection settings are enabled.

### Android prereleases

The separate Android workflow tests pull requests with read-only repository access. A push to the named Android release branch can publish a prerelease after the emulator job passes. Only the publish job requests contents write access. The build job signs twice with the same temporary test key and compares the APKs. The publish job checks SHA256SUMS on the downloaded artifact. The test key is never an uploaded artifact. This verifies same-run consistency, with no persistent signer identity across releases.

For stable releases, configure a protected signing service or managed signing environment under maintainer control. Pin and verify the expected certificate fingerprint independently. Keep credentials out of pull request builds, build logs, repository files and uploaded artifacts. Verify an in-place upgrade on a real phone before offering stable updates. Treat the existing test-signed APKs as disposable.
