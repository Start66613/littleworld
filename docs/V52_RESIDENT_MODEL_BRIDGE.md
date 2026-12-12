# Resident companion model gateway

The optional standard-library bridge proposes one visible action, eligible outfit or
short fictional line. The device validates eligibility and expiry, renders completed
interactions and continues operating when the bridge or model is absent.

## Run

- Offline smoke test: `python tools/resident_model_bridge.py` at `127.0.0.1:8783`.
  Every result is marked `offline`.
- Real local model: start an existing compatible inference application, then use
  `python tools/resident_model_bridge.py --mode model --model YOUR_MODEL`.
  The default upstream is `http://127.0.0.1:11434/v1/chat/completions`. Override with
  `--provider-url` for a different OpenAI-compatible endpoint. The bridge neither
  installs, loads nor downloads a model. Set `--provider-json-schema` for a provider
  supporting OpenAI-style constrained output (verified on llama.cpp).
- Remote model: opt in with `--allow-remote-provider` and a specifically selected
  HTTPS provider URL. If needed, set `LW_RESIDENT_MODEL_API_KEY` in the host's
  environment, not on the board or the command line. No retries; the session's
  `--max-model-requests` limit defaults to 120 (maximum 500).
- Board on a trusted LAN: explicitly set `--bind PRIVATE_PC_IP --allow-lan` and
  set a fresh strong `LW_RESIDENT_BRIDGE_TOKEN`. Use the same token and endpoint on
  the board. Generate a token with Python's `secrets.token_hex(20)` if needed.
  Do not forward the port to the Internet or open it on an untrusted network.
  Board-side LAN HTTP is **not encrypted**; observers on that LAN could replay the
  token or see the fictional game state. The upstream key never goes to the board.
  The script does not create firewall rules.

## Contract

POST `/v1/resident` with JSON UTF-8 and explicit Content-Length, max 1024 bytes,
and Bearer authentication when configured (mandatory off loopback). No chunking.

    {"v":1,"id":53,"actor":1,"kind":"move","scene":"room","weather":"clear","choices":[1,2],"event":"none"}
    {"v":1,"id":53,"actor":1,"kind":"move","choice":2,"line":"","source":"offline"}

- Nonzero uint32 id; actor 0 or 1; kind move, outfit or dialogue. Scene is room or yard.
  Weather is clear, cloudy, rain, storm, snow or unknown.
- Event is none or read_and_return (room only; use a genuinely completed interaction).
- Move choices: subset of 0 window, 1 rug, 2 bookshelf, 3 watch pet. Outfit choices:
  subset of 0 base, 1 knits, 2 winter, 3 lounge. Non-dialogue replies choose one
  supplied ID with an empty line. Dialogue choices are empty and choice is null.
  A line is plain UTF-8 text, at most 48 Unicode scalars and 144 bytes. The model
  selects from the actor's short authored lines grounded in the observed event.
  It does not freely narrate new behavior.
- No raw chat, prompts, user names, locations, remembered notes or file paths
  are accepted. Upstream sees only fictional persona and bounds-checked game facts.
  Model output is not evidence of game events and is not a command.
- Only validated inference returns source model. Busy, timed out, missing, bad or
  exhausted upstream uses offline. Each process allows one upstream request in flight.
  Neither requests, responses nor credentials are logged.

Run `python -B tools/test_resident_model_bridge.py` for real local HTTP transport,
authentication, serialization, budget, rejection and timeout tests. The fake upstream
tests plumbing without claiming a real LLM result.

## Windows local model sanity check

With the official [llama.cpp b13072](https://github.com/ggml-org/llama.cpp/releases/tag/b13072)
CPU build and official [Qwen2.5 0.5B Instruct Q4_K_M](https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF), run locally:

    llama-server.exe -m qwen2.5-0.5b-instruct-q4_k_m.gguf --alias lw-resident-qwen --host 127.0.0.1 --port 11434 --ctx-size 1024 --parallel 1 --threads 6 --n-gpu-layers 0
    python tools/resident_model_bridge.py --mode model --model lw-resident-qwen --provider-json-schema

A real local model selects actions, outfits and grounded lines. For this small model
we deliberately use selected dialogue rather than letting it invent facts. Game events
and memories remain authoritative on the device.
