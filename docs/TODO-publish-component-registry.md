# Releasing the component

How to release a version of [`averyy/usb_host_uac2`](https://components.espressif.com/components/averyy/usb_host_uac2) on GitHub and in the ESP Component Registry, and what is still open around it. It has been published since version 0.1.3 (2026-10-29).

## Steps

1. Set the version in:
   - `components/usb_host_uac2/idf_component.yml`
   - `UAC2_HOST_VER_MAJOR`, `UAC2_HOST_VER_MINOR` and `UAC2_HOST_VER_PATCH` in `components/usb_host_uac2/include/usb/uac2_host.h`
   - `PROJECT_VER` in the root `CMakeLists.txt`
   - `components/usb_host_uac2/examples/basic_playback/main/idf_component.yml`, which the registry's copy of the example uses
   - the documents. Search them for the last version: `git grep -nF "0.3.1" -- '*.md' llms.txt`
2. Give the "Unreleased" section in `components/usb_host_uac2/CHANGELOG.md` the version and date. What existing callers must change goes under "Breaking Changes".
3. Commit, push to `main`, run every build with `gh workflow run build.yml --ref main`, and wait for it.
4. Tag and release. `NOTES` is a file with the version's CHANGELOG section:

   ```sh
   git tag -a vX.Y.Z -m vX.Y.Z && git push origin vX.Y.Z
   gh release create vX.Y.Z --title vX.Y.Z --notes-file NOTES
   ```

5. Publish. The workflow builds the example, then uploads the component. A version can be uploaded only once.

   ```sh
   gh workflow run publish-component.yml --ref main -f namespace=averyy -f execute_upload=true
   ```

6. Check, about 5 minutes later: the registry page, and in a new project

   ```sh
   idf.py add-dependency "averyy/usb_host_uac2^X.Y.Z"
   idf.py create-project-from-example "averyy/usb_host_uac2^X.Y.Z:basic_playback"
   ```

- The upload uses GitHub OIDC. The registry trusts `Averyy/esp-uac2-host`, workflow `publish-component.yml`, branch `main` (Permissions, averyy, usb_host_uac2, Trusted Uploaders).
- `compote component pack --name usb_host_uac2` in a copy of the component folder shows what will be uploaded. `files.exclude` in the manifest keeps local build output out.
- In this repository, the example's manifest has an `override_path` to the local component. The published copy doesn't have it, so a project created from the example fetches the published component.

## Open

- [ ] Announce the driver: ESP32 forum, r/esp32
- [ ] List of tested devices in the component README, as reports come in
- [ ] Espressif's answer to the [offer of 2026-10-29](https://github.com/espressif/esp-usb/issues/173#issuecomment-6510933805) to take the driver into esp-usb. If they want a pull request, its title starts with `USB-173: `
