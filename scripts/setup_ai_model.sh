#!/usr/bin/env bash
# ==============================================================================
# setup_ai_model.sh — On-Demand Local Coding Model Setup for `cituc -ai`
# Pulls a lightweight local coding LLM (default: qwen2.5-coder:3b; also
# supports qwen2.5-coder:1.5b and qwen3:1.7b) via Ollama for Apple Silicon macOS.
# ==============================================================================
set -euo pipefail

MODEL="${1:-qwen2.5-coder:3b}"
OLLAMA_URL="${OLLAMA_HOST:-http://127.0.0.1:11434}"

echo "========================================================================"
echo "  cituc -ai Local Coding Model Setup"
echo "  Target model : ${MODEL}"
echo "  Ollama API   : ${OLLAMA_URL}"
echo "========================================================================"

if ! command -v ollama >/dev/null 2>&1; then
    echo "[cituc-ai] 'ollama' was not found on PATH."
    echo ""
    echo "Install Ollama on macOS Apple Silicon with Homebrew:"
    echo "  brew install ollama"
    echo ""
    echo "Or download the macOS app from: https://ollama.com/download"
    echo "After installing, start the local daemon with:"
    echo "  ollama serve"
    echo "and re-run this script:"
    echo "  ./scripts/setup_ai_model.sh ${MODEL}"
    exit 1
fi

echo "[cituc-ai] Found ollama: $(command -v ollama)"

# Check if local Ollama server is reachable
if ! curl -sf "${OLLAMA_URL}/api/tags" >/dev/null 2>&1; then
    echo "[cituc-ai] Ollama daemon is not responding at ${OLLAMA_URL}."
    echo "[cituc-ai] Starting 'ollama serve' in the background..."
    nohup ollama serve >/tmp/cituc_ollama.log 2>&1 &
    sleep 2
    if ! curl -sf "${OLLAMA_URL}/api/tags" >/dev/null 2>&1; then
        echo "[cituc-ai] Please start Ollama manually ('ollama serve') and re-run."
        exit 1
    fi
fi

echo "[cituc-ai] Pulling lightweight local coding model '${MODEL}'..."
ollama pull "${MODEL}"

echo "[cituc-ai] Verifying model availability..."
if ollama list | grep -q "${MODEL%%:*}"; then
    echo "[cituc-ai] Ready! You can now run:"
    echo "  ./cituc examples/02_matrix_sensor_stats.citu -ai --ai-model ${MODEL} --stats"
else
    echo "[cituc-ai] Warning: model '${MODEL}' did not appear in 'ollama list'."
    exit 1
fi
