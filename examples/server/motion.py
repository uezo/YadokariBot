"""Forward one motion from the answer section of each AIAvatarKit response."""

MOTION_NAMES = {
    "forward", "backward", "turn_left", "turn_right",
    "sit", "crouch", "prone", "wave_hands", "wave_hand", "dance", "wiggle", "stop",
}


def motion_attributes(attributes: dict[str, str]) -> dict | None:
    name = attributes.get("name", "").strip().lower()
    if name not in MOTION_NAMES:
        return None
    motion = {"name": name}
    if name != "stop" and "duration_ms" in attributes:
        value = attributes["duration_ms"].strip()
        if not (value.isascii() and value.isdecimal() and len(value) <= 10):
            return None
        duration = int(value)
        if not 0 < duration <= 0xFFFFFFFF:
            return None
        motion["duration_ms"] = duration
    return motion


def register_motion(adapter):
    adapter.register_control_tag("motion", resolver=motion_attributes)

    @adapter.on_response
    async def attach_motion(response, sts_response):
        data = adapter.sessions[response.session_id].data
        state = data.get("response_motion")
        tx = response.transaction_id
        if response.type in ("accepted", "stop"):
            data.pop("response_motion", None)
            return
        if response.type == "start" and tx:
            if not state or state["id"] != tx:
                data["response_motion"] = {"id": tx, "in_answer": False}
            return
        if not state or state["id"] != tx:
            return
        metadata = response.metadata or {}
        if response.type in ("final", "canceled", "error") or metadata.get("is_guardrail_triggered"):
            data.pop("response_motion", None)
            return
        if response.type != "chunk" or state.get("sent"):
            return

        # The opening tag, a silent motion tag and the spoken answer can be separate chunks.
        text = response.text or ""
        before, opening, rest = text.partition("<answer>")
        if opening or response.voice_text_tag == "answer":
            state["in_answer"] = True
        if not state["in_answer"]:
            return
        answer, closing, after = (rest if opening else text).partition("</answer>")
        if closing:
            state["in_answer"] = False
        if response.voice_text_tag not in (None, "answer"):
            return

        tags = response.control_tags or []
        # Ignore any tags outside the answer when multiple sections share a chunk.
        if (opening and before) or after:
            tags = adapter.parse_control_tags(answer)
        for tag in tags:
            if tag.name == "motion":
                if "motion" not in metadata:
                    response.metadata = {**metadata, "motion": tag.attributes}
                state["sent"] = True
                break
