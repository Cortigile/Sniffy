# Release tags

Versions come from [`versions.toml`](versions.toml). Pushing a `desktop-v*` tag runs
`.github/workflows/release.yml`.

| Tag | Kind | GitHub release | Web app (FTP) | Website downloads / in-app updater | MCP package + manuals |
|---|---|---|---|---|---|
| `desktop-v1.4.0` | stable | release | `app/` | yes | published |
| `desktop-v1.4.0-rc.1` (`-beta.N`, `-alpha.N`) | pre-release | **pre-release** | `app/beta/` | no (website skips pre-releases) | not published |

The base `X.Y.Z` of every tag must equal `[desktop] version` in `versions.toml`; the binaries always
carry `X.Y.Z`. Typical flow: tag `-rc.1`, test the installers and `/app/beta/`, tag `-rc.2` if needed,
then tag the stable `desktop-vX.Y.Z` on the fixed commit. Delete a bad pre-release (release and tag)
when it is no longer needed.

```powershell
tools\release\desktop_release.ps1 -Prerelease rc.1   # desktop-v<version>-rc.1
tools\release\desktop_release.ps1                    # desktop-v<version> (stable)
```

`mcp-v*` tags and `mcp_release.ps1` are independent of this and unchanged. During an app release the MCP
package is built whenever `packages/sniffy_mcp` changed, but only a stable app release publishes it.

The web app deploy and its FTP secrets are described in [`WEB_BUILD.md`](../../WEB_BUILD.md#cicd).
