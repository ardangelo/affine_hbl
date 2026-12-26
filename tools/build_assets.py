"""Stage alternate bindings without replacing the canonical cartridge assets."""
from pathlib import Path
from . import generate_demo_assets as demo


def build(out):
    out.mkdir(parents=True, exist_ok=True)
    world, assets = demo.compile_level(demo.ROOT/'maps/doorway.json', demo.ASSET_MAP)
    surfaces, materials, palette = demo.artwork()
    tiles, _ = demo.compose(surfaces, materials)
    banks, table = demo.allocate_banks(tiles, assets['tilemap'], world)
    demo.allocate_portal_tiles(world, banks, table, surfaces)
    demo.write_header(banks, table, palette, *demo.load_obj_assets(assets), surfaces, world,
                      out/'demo_assets.gen.hpp', spectrum=False)
    runner = demo.runner_art.compile_art(world["sprite_patches"], demo.ART/"armory.png",
                                         assets["obj_image_path"], spectrum=False)
    demo.runner_art.emit(runner, out/"runner_art.gen.hpp")


if __name__ == '__main__':
    build(Path('build/exposure/game/generated'))
