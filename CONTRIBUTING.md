# Contributing

Report the product variant, SoC, kernel release and commit. Include only the relevant failure and a minimal reproducer. Read the output of `tools/status` before posting it. A different board ID needs separate review.

For a driver change, run `make test` and build against the patched tree. Report host tests, cross-builds, virtual boots and hardware results separately. A successful build establishes compatibility with a particular kernel ABI only.

Keep locally generated headers and modules outside commits. Do not attach full boot logs, device-tree dumps, SSH keys, wireless credentials, calibration data, disk images, OEM firmware or biometric data. Preserve existing licensing notices.
