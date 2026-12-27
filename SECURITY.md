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
