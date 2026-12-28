"""Image pipeline placeholder; exact output format must come from captures."""

def prepare_image(input_path: str, output_path: str) -> None:
    raise NotImplementedError(
        "Do not assume JPEG/RGB dimensions yet; determine P210R payload format first."
    )
