# Netzac Flatpak repository (GitHub Pages)

Netzac ships a signed Flatpak OSTree repository on GitHub Pages.
Add it once. New versions arrive with `flatpak update`.

## Install and update

```sh
flatpak remote-add --user netzac \
  https://guimaraeslucas.github.io/netzac/repo/netzac.flatpakrepo
flatpak install --user netzac br.com.g3pix.netzac
flatpak update
```

Remove the app or the remote:

```sh
flatpak uninstall --user br.com.g3pix.netzac
flatpak remote-delete --user netzac
```

## Verify

- Remote file: <https://guimaraeslucas.github.io/netzac/repo/netzac.flatpakrepo>
- Repository: <https://guimaraeslucas.github.io/netzac/repo/>
- Site root: <https://guimaraeslucas.github.io/netzac/> (small landing page)
- Check the installed app: `flatpak info --user br.com.g3pix.netzac`
- Check the remote: `flatpak remote-list --user`

The repository is signed with GPG. Flatpak verifies the signature
on every install and update.

## How it works

Workflow: `.github/workflows/publish-flatpak-repo.yml`.

- Trigger: push to `main` that touches the Flatpak manifest or the
  workflow, version tags (`v*`), or manual run.
- Build: one job per architecture (`x86_64`, `aarch64`). Each job
  restores the previous OSTree repo from the `flatpak-repo` branch,
  builds incrementally into it with `flatpak-builder --repo`, signs
  the commit, and generates static deltas. `--force-clean` cleans
  only the build directory, never the repo.
- Publish: merges both architectures with `ostree pull-local`,
  regenerates static deltas and the signed summary, writes
  `repo/netzac.flatpakrepo`, pushes the merged repo back to the
  `flatpak-repo` branch, and uploads it as the GitHub Pages artifact.
  The artifact holds a small `index.html` at the site root and the
  repository in a `repo/` directory, because a project site is
  served under `/netzac/`. Publishing the repository at the artifact
  root would put it at `/netzac/netzac.flatpakrepo`, and the
  documented `/netzac/repo/netzac.flatpakrepo` URL would return 404.
- Empty directories: Git and the artifact store do not keep them.
  After a restore from the branch, and after each artifact download,
  the workflow recreates `refs/remotes` and the other empty OSTree
  directories. Without them, `ostree refs` fails with
  `Listing refs: opendir(refs/remotes): No such file or directory`.
  On the first build there is no repo to restore: the directory stays
  empty so that `flatpak build-export` can create a new OSTree repo.
- Workflow files: the push to `flatpak-repo` keeps the `.github`
  directory that it clones from the default branch, so the commit
  never creates, changes or deletes files under `.github/workflows`.
  The `GITHUB_TOKEN` cannot push such a commit, and the failure
  looks like `Permission to <repo>.git denied to
  github-actions[bot]` (403).
- Deploy: GitHub Pages serves the artifact.
- Verify: a separate job installs the app from the live Pages URL.
  This proves the remote, the signature and the download work.

The `flatpak-repo` branch is the durable store of the OSTree
history. Without it, every run would start from an empty repo and
no static deltas could be generated. Runs are serialized with a
concurrency group, so two builds never write the repo at once.
The first build after setup is a full export; later builds update
incrementally through deltas.

The single-file `.flatpak` bundles from `release-flatpak.yml`
still exist. The OSTree repository is the update channel; the
bundle is the one-off install.

## Runtime version

The workflow reads the runtime version from
`packaging/flatpak/br.com.g3pix.netzac.yml`, like
`release-flatpak.yml` does. The manifest pins
`org.kde.Platform` **6.11**, `org.kde.Sdk` **6.11** and
`io.qt.qtwebengine.BaseApp` **6.11**.

Do not downgrade to 6.8. Version 6.8 is end-of-life on Flathub
(the Flathub linter reports `runtime-is-eol-org.kde.Platform-6.8`),
and the QtWebEngine BaseApp lists only 6.10 and 6.11 as supported
branches (<https://github.com/flathub/io.qt.qtwebengine.BaseApp>).

## Remaining step before the first deploy

The workflow is ready to push. Two human steps are still
required.

First, add these two repository secrets in Settings -> Secrets
and variables -> Actions:

- `FLATPAK_GPG_PRIVATE_KEY`
- `FLATPAK_GPG_PUBLIC_KEY_B64`

Without them the workflow fails fast with a clear error and
nothing is signed or published.

Second, confirm that the workflow may write to the repository.
The publish job pushes the `flatpak-repo` branch with
`contents: write`, so the token needs write access. Open
Settings -> Actions -> General -> Workflow permissions, select
**Read and write permissions** and click Save.

If the automatic token still cannot push, create a fine-grained
personal access token with **Contents: Read and write** for this
repository and add it as the secret `FLATPAK_REPO_TOKEN`. The
workflow uses that secret instead of the automatic token when it
exists.

Also set GitHub Pages to use "GitHub Actions" as its build
source in Settings -> Pages, then run the workflow manually from
the Actions tab.
