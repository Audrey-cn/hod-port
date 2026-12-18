from pathlib import Path
from PIL import Image


def verify_atlas(folder, name, expected):
    if not isinstance(expected, dict):
        raise ValueError("expected 必须是字典")

    atlas_path = Path(folder) / (name + ".png")
    metadata_path = Path(folder) / (name + ".txt")

    with Image.open(atlas_path) as source:
        if source.mode != "RGBA":
            raise ValueError("图集必须是 RGBA 图像")
        atlas = source.copy()

    lines = metadata_path.read_text(encoding="utf-8").splitlines()
    atlas_width, atlas_height = atlas.size
    rectangles = {}
    occupied = Image.new("L",atlas.size)
    line_index = 0

    for action in sorted(expected):
        frames = expected[action]
        if not isinstance(frames, list) or not frames:
            raise ValueError(f"动作 {action} 没有帧")

        for frame_index, frame in enumerate(frames):
            if line_index >= len(lines):
                raise ValueError(f"动作 {action} 第 {frame_index} 帧缺少元数据")

            fields = lines[line_index].split()
            line_index += 1
            if len(fields) != 8:
                raise ValueError(f"第 {line_index} 行必须包含 8 个整数")

            try:
                row_action, duration, u, v, w, h, dx, dy = map(int, fields)
            except ValueError as exc:
                raise ValueError(f"第 {line_index} 行包含无效整数") from exc

            if row_action != action:
                raise ValueError(f"第 {line_index} 行动作顺序错误")
            if duration <= 0:
                raise ValueError(f"动作 {action} 第 {frame_index} 帧时长无效")

            try:
                expected_duration, (original_dx, original_dy, original) = frame
            except (TypeError, ValueError) as exc:
                raise ValueError(f"动作 {action} 第 {frame_index} 帧格式错误") from exc

            if type(expected_duration) is not int or expected_duration <= 0:
                raise ValueError(f"动作 {action} 第 {frame_index} 帧期望时长无效")
            if duration != expected_duration:
                raise ValueError(f"动作 {action} 第 {frame_index} 帧时长不符")
            if not isinstance(original, Image.Image) or original.mode != "RGBA":
                raise ValueError(f"动作 {action} 第 {frame_index} 帧原图必须是 RGBA")

            bounds = original.getchannel("A").getbbox()
            if bounds is None:
                crop = Image.new("RGBA", (1, 1))
                expected_dx, expected_dy = original_dx, original_dy
            else:
                left, top, right, bottom = bounds
                crop = original.crop(bounds)
                expected_dx = original_dx + left
                expected_dy = original_dy + top

            if (dx, dy) != (expected_dx, expected_dy):
                raise ValueError(f"动作 {action} 第 {frame_index} 帧偏移不符")
            if (w, h) != crop.size:
                raise ValueError(f"动作 {action} 第 {frame_index} 帧尺寸不符")
            if u < 1 or v < 1 or w < 1 or h < 1:
                raise ValueError(f"第 {line_index} 行矩形尺寸或边距无效")
            if u + w + 1 > atlas_width or v + h + 1 > atlas_height:
                raise ValueError(f"第 {line_index} 行矩形超出图集或边距不足")

            rect = (u, v, w, h)
            if rect not in rectangles:
                extent=(u,v,u+w,v+h)
                if occupied.crop(extent).getbbox():
                    raise ValueError(f"第 {line_index} 行矩形与其他帧重叠")
                occupied.paste(255,extent)
                actual = atlas.crop((u, v, u + w, v + h))
                if actual.tobytes() != crop.tobytes():
                    raise ValueError(f"动作 {action} 第 {frame_index} 帧像素不符")

                border = (
                    (u - 1, v - 1, u + w + 1, v),
                    (u - 1, v + h, u + w + 1, v + h + 1),
                    (u - 1, v, u, v + h),
                    (u + w, v, u + w + 1, v + h),
                )
                for box in border:
                    if atlas.crop(box).getchannel("A").getbbox() is not None:
                        raise ValueError(f"第 {line_index} 行矩形四周存在非透明像素")

                rectangles[rect] = actual.tobytes()
            elif rectangles[rect] != crop.tobytes():
                raise ValueError(f"动作 {action} 第 {frame_index} 帧像素不符")

    if line_index != len(lines):
        raise ValueError("元数据包含多余行")

    return line_index
