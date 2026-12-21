# Final 2D Layout Artifacts (GitHub Releases)

To keep the Git repository lightweight and within GitHub's 100 MB per-file limit, the **14 final 2D designs (28 files: `final.def` and `final.v`)** are distributed as deterministic `.gz` attachments on the GitHub Release (`v1.0.0`, 218.5 MB total, max 23.7 MB per file).

- `manifest.json`: Structured metadata with exact raw and gzipped byte lengths and 64-character SHA-256 digests.
- `SHA256SUMS`: SHA-256 digests of the 28 compressed `.gz` release assets.
- `SHA256SUMS.raw`: SHA-256 digests of the 28 decompressed `.def` and `.v` files (verified directly against the immutable signoff records for Table 3).

Use `scripts/download_artifacts.py` and `scripts/verify_artifacts.py` to fetch and verify designs cleanly.
