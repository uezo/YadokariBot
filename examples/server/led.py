"""Allow one LED instruction in the answer section of each AIAvatarKit response."""

LED_PRESETS = {"gaming", "comet", "breathe", "candle", "off"}


def led_attributes(attributes: dict[str, str]) -> dict | None:
    if len(attributes) != 1:
        return None
    name = attributes.get("name", "").strip().lower()
    if name in LED_PRESETS:
        return {"name": name}
    pixels = attributes.get("pixels", "")
    if len(pixels) == 15 and pixels.isascii() and pixels.isdecimal():
        return {"pixels": pixels}
    return None


def _answer_led(adapter, response, state):
    # The opening tag, a silent LED instruction and speech can be separate chunks.
    text = response.text or ""
    before, opening, rest = text.partition("<answer>")
    if opening or response.voice_text_tag == "answer":
        state["in_answer"] = True
    if not state["in_answer"]:
        return None
    _, closing, after = (rest if opening else text).partition("</answer>")
    if closing:
        state["in_answer"] = False
    if response.voice_text_tag not in (None, "answer"):
        return None

    # Keep the original tag objects and order even for chunks spanning sections.
    tags = response.control_tags or []
    start = len(adapter.parse_control_tags(before)) if opening and before else 0
    end = len(tags) - len(adapter.parse_control_tags(after)) if after else len(tags)
    return next((tag for tag in tags[start:end] if tag.name == "led"), None)


def register_led(adapter):
    adapter.register_control_tag("led", resolver=led_attributes)

    @adapter.on_response
    async def filter_led(response, sts_response):
        data = adapter.sessions[response.session_id].data
        state = data.get("response_led")
        tx = response.transaction_id
        metadata = response.metadata or {}
        ended = response.type in ("final", "canceled", "error") or metadata.get("is_guardrail_triggered")
        if response.type in ("accepted", "stop") or (ended and state and state["id"] == tx):
            data.pop("response_led", None)
            state = None
        elif response.type == "start" and tx and (not state or state["id"] != tx):
            data["response_led"] = {"id": tx, "in_answer": False, "sent": False}
        if response.type != "chunk":
            return

        # Registered tags are already on the wire object. Remove all but the
        # first valid LED instruction, including on interrupted or stale chunks.
        keep = None
        if state and state["id"] == tx and not state["sent"]:
            keep = _answer_led(adapter, response, state)
            state["sent"] = keep is not None
        if response.control_tags:
            response.control_tags = [
                tag for tag in response.control_tags if tag.name != "led" or tag is keep
            ] or None
