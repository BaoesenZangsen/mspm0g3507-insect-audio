import argparse
import struct
import wave
from pathlib import Path

CAPACITY = 16 * 1024 * 1024
HEADER_BYTES = 256
MAX_ASSETS = 8
IMAGE_SIZE = (128, 64)


def read_pcm(path):
    with wave.open(path, "rb") as wav:
        if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 24000):
            raise ValueError(f"{path}: expected 24 kHz mono 16-bit PCM WAV")
        frames = wav.getnframes()
        if not 0 < frames <= (CAPACITY - HEADER_BYTES) // 2:
            raise ValueError(f"{path}: sample count exceeds Flash capacity or is zero")
        pcm = wav.readframes(frames)
        if len(pcm) != 2 * frames:
            raise ValueError(f"{path}: truncated WAV data")
        return pcm


def read_image(path):
    try:
        from PIL import Image, ImageOps
    except ImportError as exc:
        raise ValueError("image conversion requires Pillow") from exc

    with Image.open(path) as source:
        image = ImageOps.contain(ImageOps.exif_transpose(source).convert("RGB"), IMAGE_SIZE)
        padded = Image.new("RGB", IMAGE_SIZE, (8, 8, 24))
        padded.paste(image, ((IMAGE_SIZE[0] - image.width) // 2, (IMAGE_SIZE[1] - image.height) // 2))
    pixels = padded.tobytes()
    encoded = bytearray()
    for offset in range(0, len(pixels), 3):
        r, g, b = pixels[offset:offset + 3]
        encoded.extend(struct.pack(">H", (r >> 3) << 11 | (g >> 2) << 5 | (b >> 3)))
    return encoded


def pack_assets(arguments):
    if len(arguments) > MAX_ASSETS:
        raise ValueError(f"at most {MAX_ASSETS} asset entries are supported")
    image = bytearray(HEADER_BYTES)
    image[:6] = b"INS1" + bytes((len(arguments), 1))
    seen = set()
    for index, (id_text, wav, png) in enumerate(arguments):
        asset_id = int(id_text, 10)
        if not 1 <= asset_id <= 255 or asset_id in seen:
            raise ValueError(f"invalid or duplicate asset ID {id_text}")
        if wav == png == "-":
            raise ValueError(f"asset {id_text}: provide a recording or image")
        seen.add(asset_id)

        pcm_addr = pcm_samples = image_addr = 0
        if wav != "-":
            pcm = read_pcm(wav)
            pcm_addr, pcm_samples = len(image), len(pcm) // 2
            image.extend(pcm)
        if png != "-":
            image_addr = len(image)
            image.extend(read_image(png))
        if len(image) > CAPACITY:
            raise ValueError("packed resources exceed W25Q128 capacity")
        struct.pack_into("<B3xIII", image, 8 + 16 * index, asset_id,
                         pcm_addr, pcm_samples, image_addr)
    return image


def main():
    parser = argparse.ArgumentParser(description="Build a W25Q128 image for InsectAudio.")
    parser.add_argument("output", type=Path, help="new binary image path")
    parser.add_argument("--asset", action="append", nargs=3, required=True,
                        metavar=("ID", "WAV", "IMAGE"),
                        help="add a class entry, using - for a missing recording or picture")
    args = parser.parse_args()
    try:
        image = pack_assets(args.asset)
        with args.output.open("xb") as output:
            output.write(image)
    except (OSError, ValueError, wave.Error, EOFError) as exc:
        parser.error(str(exc))
    print(f"{args.output}: {len(image)} bytes, program starting at Flash address 0x000000")


if __name__ == "__main__":
    main()
