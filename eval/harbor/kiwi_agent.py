"""Harbor custom agent adapter for Kiwi (Blood agent with embedded QuickJS codemode).

Usage:
    PYTHONPATH=<kiwi repo>/eval/harbor harbor run ... \
        -a kiwi_agent:KiwiAgent \
        --ak model=magpie/openkodo/deepseek-v4.1-flash-1214

The model endpoint defaults to the local magpie gateway forwarded into the
container at http://host.docker.internal:3425/v1. Kiwi traces and
summary.jsonl are written under /logs/agent/kiwi/logs.
"""

from __future__ import annotations

import json
import os
import shlex
import tempfile
from pathlib import Path, PurePosixPath
from typing import Any, override

from harbor.agents.base import BaseAgent
from harbor.agents.capabilities import AgentCapabilities
from harbor.environments.base import BaseEnvironment
from harbor.models.agent.context import AgentContext, ModelUsage

DEFAULT_KIWI_REPO = "/Users/gepeng/Documents/coolweb/kiwi"
DEFAULT_MODEL = "openkodo/deepseek-v4.1-flash-1214"
DEFAULT_BASE_URL = "http://host.docker.internal:3425/v1"
DEFAULT_API_KEY = "magpie"

REMOTE_BIN_DIR = PurePosixPath("/opt/kiwi/bin")
REMOTE_INSTRUCTION = PurePosixPath("/tmp/kiwi-instruction.txt")
REMOTE_OUT_DIR = PurePosixPath("/logs/agent/kiwi")


class KiwiAgent(BaseAgent):
    """Kiwi: a minimal Blood coding agent with embedded QuickJS codemode."""

    capabilities = AgentCapabilities(base_url=True, reasoning_effort=True)

    @staticmethod
    @override
    def name() -> str:
        return "kiwi"

    @override
    def version(self) -> str | None:
        return "0.0.12"

    def __init__(
        self,
        *args: Any,
        model: str | None = None,
        base_url: str | None = None,
        api_key: str = DEFAULT_API_KEY,
        timeout_sec: float | str | None = None,
        max_turns: int | str = 60,
        reasoning_effort: str | None = None,
        kiwi_repo: str = DEFAULT_KIWI_REPO,
        **kwargs: Any,
    ) -> None:
        raw_model = (
            model
            or os.environ.get("KIWI_EVAL_MODEL")
            or kwargs.get("model_name")
            or DEFAULT_MODEL
        )
        # Harbor passes "magpie/provider/model"; the gateway expects "provider/model".
        if raw_model.startswith("magpie/"):
            raw_model = raw_model[len("magpie/"):]
        self._kiwi_model = raw_model
        self._kiwi_base_url = base_url or os.environ.get("KIWI_EVAL_BASE_URL") or DEFAULT_BASE_URL
        self._kiwi_api_key = api_key
        self._kiwi_timeout_sec = float(timeout_sec) if timeout_sec is not None else 1200.0
        self._kiwi_max_turns = int(max_turns)
        self._kiwi_reasoning_effort = (reasoning_effort or os.environ.get("KIWI_EVAL_REASONING_EFFORT") or "").strip()
        self._kiwi_repo = Path(kiwi_repo)
        self._kiwi_last_rc: int | None = None
        super().__init__(*args, **kwargs)

    async def _upload_text(self, environment: BaseEnvironment, text: str, remote: str) -> None:
        with tempfile.NamedTemporaryFile("w", delete=False) as f:
            f.write(text)
            local = f.name
        try:
            await environment.upload_file(local, remote)
        finally:
            os.unlink(local)

    @override
    async def setup(self, environment: BaseEnvironment) -> None:
        binary = self._kiwi_repo / "build" / "kiwi-linux-amd64"
        if not binary.exists():
            raise RuntimeError(f"Linux kiwi binary not found at {binary}")
        await environment.exec(
            f"mkdir -p {shlex.quote(str(REMOTE_BIN_DIR))} {shlex.quote(str(REMOTE_OUT_DIR))}/logs",
            timeout_sec=30,
        )
        await environment.upload_file(binary, f"{REMOTE_BIN_DIR}/kiwi")
        await environment.exec(
            f"chmod +x {shlex.quote(str(REMOTE_BIN_DIR))}/kiwi",
            timeout_sec=30,
        )

    @override
    async def run(
        self,
        instruction: str,
        environment: BaseEnvironment,
        context: AgentContext,
    ) -> None:
        await self._upload_text(environment, instruction, str(REMOTE_INSTRUCTION))
        budget = int(self._kiwi_timeout_sec)
        cmd = (
            "set -o pipefail; "
            f"export KIWI_BASE_URL={shlex.quote(self._kiwi_base_url)}; "
            f"export KIWI_API_KEY={shlex.quote(self._kiwi_api_key)}; "
            f"export KIWI_MODEL={shlex.quote(self._kiwi_model)}; "
            f"export KIWI_LOG_DIR={shlex.quote(str(REMOTE_OUT_DIR))}/logs; "
            f"export KIWI_TIME_BUDGET_SEC={budget}; "
            + (f"export KIWI_REASONING_EFFORT={shlex.quote(self._kiwi_reasoning_effort)}; " if self._kiwi_reasoning_effort else "")
            + f"export KIWI_OUTPUT_DIR=/tmp/kiwi-output; "
            f"mkdir -p \"$KIWI_LOG_DIR\" \"$KIWI_OUTPUT_DIR\"; "
            f"{shlex.quote(str(REMOTE_BIN_DIR))}/kiwi agent \"$(cat {shlex.quote(str(REMOTE_INSTRUCTION))})\" {self._kiwi_max_turns} "
            f"> {shlex.quote(str(REMOTE_OUT_DIR))}/kiwi.txt 2> {shlex.quote(str(REMOTE_OUT_DIR))}/kiwi.err; "
            f"echo $? > {shlex.quote(str(REMOTE_OUT_DIR))}/exit_code"
        )
        result = await environment.exec(cmd, timeout_sec=budget)
        self._kiwi_last_rc = result.return_code
        self.logger.info("Kiwi run finished (model=%s rc=%s)", self._kiwi_model, result.return_code)

    @override
    def populate_context_post_run(self, context: AgentContext) -> None:
        context.metadata = {
            "kiwi_model": self._kiwi_model,
            "kiwi_base_url": self._kiwi_base_url,
            "kiwi_reasoning_effort": self._kiwi_reasoning_effort,
            "kiwi_exit_code": self._kiwi_last_rc,
        }
        logs_root = self.logs_dir / "kiwi" / "logs"
        summary = logs_root / "summary.jsonl"
        if not summary.exists():
            return
        prompt_tokens = 0
        completion_tokens = 0
        turns = 0
        elapsed_ms = 0
        for line in summary.read_text(errors="ignore").splitlines():
            try:
                rec = json.loads(line)
            except Exception:
                continue
            if rec.get("type") != "session_summary":
                continue
            prompt_tokens += int(rec.get("prompt_tokens") or 0)
            completion_tokens += int(rec.get("completion_tokens") or 0)
            turns += int(rec.get("turns") or 0)
            elapsed_ms += int(rec.get("elapsed_ms") or 0)
        if prompt_tokens or completion_tokens:
            context.n_input_tokens = prompt_tokens
            context.n_output_tokens = completion_tokens
        context.metadata.update({
            "kiwi_turns": turns,
            "kiwi_elapsed_ms": elapsed_ms,
        })
