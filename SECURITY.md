# Security and Compliance Policy

- **No Credentials or Private Infrastructure**: This repository contains zero API keys, authentication tokens, private hostnames, private infrastructure IP addresses, or internal cluster paths. All model-calling harnesses read credentials exclusively from environment variables (e.g., `LLM_API_KEY`); local defaults use standard loopback (`http://127.0.0.1:8000/v1`).
- **No Commercial EDA Backends**: To respect commercial EDA software license terms (EULA), no commercial EDA invocation scripts, proprietary Tcl commands, vendor tool identifiers, license configurations, or vendor-specific log parsers are distributed in this repository. External signoff integration is exposed strictly via the abstract `SignoffBackend` protocol (`verification/backends/interface.py`).
- **Reporting Issues**: If you discover any unintended credential, path, or license issue, please open a private security advisory or contact the authors directly.
