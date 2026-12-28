"""P210R protocol placeholder.

Do not add guessed opcodes or packet layouts. Populate from verified captures.
"""

class ProtocolNotImplemented(RuntimeError):
    pass

class KodakP210R:
    async def connect(self) -> None:
        raise ProtocolNotImplemented("P210R handshake has not been captured")

    async def get_status(self):
        raise ProtocolNotImplemented("P210R status command has not been identified")

    async def print_image(self, image_path: str):
        raise ProtocolNotImplemented("P210R image format and print sequence are unknown")

    async def disconnect(self) -> None:
        raise ProtocolNotImplemented("P210R disconnect sequence has not been identified")
