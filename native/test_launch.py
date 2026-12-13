"""Exercise the actual launcher without starting SteamVR."""
import os
from pathlib import Path
import runpy
import shutil
import sys
import tempfile
import unittest
from unittest.mock import patch
from zipfile import ZipFile


class LaunchTest(unittest.TestCase):
    def test_import_once(self):
        cwd = Path.cwd()
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, HOME=tmp, XDG_DATA_HOME=""):
            here = Path(tmp)
            launcher = here / "launch.py"
            shutil.copyfile(Path(__file__).with_name("launch.py"), launcher)
            old = here / "Documents/Lambda1VR/valve"
            (old / "save").mkdir(parents=True)
            (old / "save/test.sav").write_bytes(b"original")
            legacy = b'custom\xff\r\nr_vbo "0"\r\nr_vbo_dlightmode "0"\r\n'
            (old / "config.cfg").write_bytes(legacy)
            (old / "opengl.cfg").touch()
            (here / "defaults").mkdir()
            (here / "defaults/config.cfg").write_text("default")
            with patch.object(os, "execv") as execute, patch.object(sys, "argv", [str(launcher), "+load", "test"]):
                with self.assertRaisesRegex(SystemExit, "Install Half-Life"):
                    runpy.run_path(str(launcher), run_name="__main__")
                self.assertFalse((here / ".local/share/Lambda1VR").exists())
                steam = here / ".local/share/Steam/steamapps"
                steam.mkdir(parents=True)
                library = here / "Other Steam Library"
                (steam / "libraryfolders.vdf").write_text(f'"path" "{library}"')
                apps = library / "steamapps"
                game = apps / "common/Half-Life"
                (game / "valve/maps").mkdir(parents=True)
                (game / "valve/maps/c0a0.bsp").touch()
                (apps / "appmanifest_70.acf").write_text('"installdir" "Half-Life"')
                try:
                    os.environ.pop("TU_DEBUG", None)
                    runpy.run_path(str(launcher), run_name="__main__")
                    self.assertEqual(os.environ["XASH3D_RODIR"], str(game))
                    self.assertEqual(Path.cwd(), here / ".local/share/Lambda1VR")
                    self.assertEqual(execute.call_args.args[1][1:], ["-game", "valve", "+load", "test"])
                    self.assertFalse(Path("valve/opengl.cfg").exists())
                    config = Path("valve/config.cfg")
                    self.assertEqual(config.read_bytes(), b'custom\xff\r\nr_vbo_dlightmode "0"\r\n')
                    self.assertEqual((old / "config.cfg").read_bytes(), legacy)
                    config.write_bytes(legacy)  # Explicit native opt-out.
                    save = Path("valve/save/test.sav")
                    self.assertEqual(save.read_bytes(), b"original")
                    save.write_bytes(b"progress")
                    runpy.run_path(str(launcher), run_name="__main__")
                    self.assertEqual(os.environ["TU_DEBUG"], "sysmem")
                    self.assertEqual(config.read_bytes(), legacy)
                    self.assertEqual(save.read_bytes(), b"progress")
                    self.assertEqual((old / "save/test.sav").read_bytes(), b"original")
                finally:
                    os.chdir(cwd)


    def test_repair_existing_menu(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            launcher = home / "launch.py"
            shutil.copyfile(Path(__file__).with_name("launch.py"), launcher)
            background = Path("resource/background")
            first = background / "800_1_a_loading.tga"
            (home / "defaults" / background).mkdir(parents=True)
            (home / "defaults" / first).write_bytes(b"Frame")
            user = home / "data"
            (user / "valve/models").mkdir(parents=True)
            (user / "valve/models/no_copy").touch()
            apk = home / "models.apk"
            with ZipFile(apk, "w") as archive:
                for row in "123":
                    for col in "abcd":
                        archive.writestr(f"assets/background/800_{row}_{col}_loading.tga", b"APK")
                archive.writestr("assets/background/../bad.tga", b"invalid")
                archive.writestr("assets/models/test.mdl", b"unused")
            load = runpy.run_path(str(launcher))["import_models"]
            load(user, "valve")
            dest = user / "valve" / background
            self.assertEqual(len(list(dest.iterdir())), 12)
            self.assertEqual((user / "valve" / first).read_bytes(), b"Frame")
            self.assertFalse((user / "valve/models/test.mdl").exists())
            self.assertFalse((dest.parent / "bad.tga").exists())
            custom = dest / "800_3_d_loading.tga"
            custom.write_bytes(b"custom")
            load(user, "valve")
            self.assertEqual(custom.read_bytes(), b"custom")

    def test_expansions(self):
        cwd = Path.cwd()
        with tempfile.TemporaryDirectory() as tmp, patch.dict(
                os.environ, HOME=tmp, XDG_DATA_HOME=tmp, LD_LIBRARY_PATH="/runtime"):
            home = Path(tmp)
            launcher = home / "launch.py"
            shutil.copyfile(Path(__file__).with_name("launch.py"), launcher)
            apps = home / ".local/share/Steam/steamapps"
            game = apps / "common/Half-Life"
            (game / "valve/maps").mkdir(parents=True)
            (game / "valve/maps/c0a0.bsp").touch()
            (apps / "appmanifest_70.acf").write_text('"installdir" "Half-Life"')
            user = home / "Lambda1VR"
            (user / "valve/save").mkdir(parents=True)
            (user / "valve/save/autosave.sav").write_bytes(b"base save")
            (user / "valve/config.cfg").write_text('r_vbo "1"')
            apk = home / "devkit-game/Lambda1VR/Lambda1VR.apk"
            apk.parent.mkdir(parents=True)
            with ZipFile(apk, "w") as assets:
                assets.writestr("assets/models/v_hand.mdl", b"base hand")
                assets.writestr("assets/bshift/models/v_hand.mdl", b"hand")
                assets.writestr("assets/gearbox/models/fixture.mdl", b"model")
                assets.writestr("assets/gearbox/sound/fixture.wav", b"sound")
                assets.writestr("assets/gearbox/../valve/override.mdl", b"invalid")
            for folder, start in (("bshift", "ba_tram1"), ("gearbox", "of0a0")):
                args = ["-game", folder, "+map", start]
                with patch.object(sys, "argv", [str(launcher), *args]), patch.object(os, "execv") as execute:
                    with self.assertRaisesRegex(SystemExit, "Install "):
                        runpy.run_path(str(launcher), run_name="__main__")
                    (game / folder / "maps").mkdir(parents=True)
                    (game / folder / "maps" / (start + ".bsp")).touch()
                    modules = home / "lib" / folder
                    modules.mkdir(parents=True)
                    (modules / "libclient.so").touch()
                    with self.assertRaisesRegex(SystemExit, "libserver.so"):
                        runpy.run_path(str(launcher), run_name="__main__")
                    execute.assert_not_called()
                    (modules / "libserver.so").touch()
                    try:
                        with patch.dict(os.environ, TU_DEBUG="nolrz"):
                            runpy.run_path(str(launcher), run_name="__main__")
                            self.assertEqual(execute.call_args.args[1][1:], args)
                            self.assertEqual(os.environ["XASH3D_GAMEDIR"], folder)
                            self.assertEqual(os.environ["LD_LIBRARY_PATH"], str(modules) + ":/runtime")
                            self.assertEqual(os.environ["XASH3D_RODIR"], str(game))
                            cfg = user / folder / "config.cfg"
                            self.assertEqual(cfg.read_text(), 'r_vbo "1"')
                            self.assertFalse((user / folder / "save/autosave.sav").exists())
                            cfg.write_text("custom")
                            runpy.run_path(str(launcher), run_name="__main__")
                            self.assertEqual(os.environ["TU_DEBUG"], "nolrz,sysmem")
                            os.environ["TU_DEBUG"] = "nolrz,gmem"
                            runpy.run_path(str(launcher), run_name="__main__")
                            self.assertEqual(os.environ["TU_DEBUG"], "nolrz,gmem")
                            self.assertEqual(cfg.read_text(), "custom")
                    finally:
                        os.chdir(cwd)
            self.assertEqual((user / "bshift/models/v_hand.mdl").read_bytes(), b"hand")
            self.assertEqual((user / "gearbox/models/v_hand.mdl").read_bytes(), b"base hand")
            self.assertEqual((user / "gearbox/sound/fixture.wav").read_bytes(), b"sound")
            self.assertFalse((user / "valve/override.mdl").exists())
            self.assertEqual((user / "valve/save/autosave.sav").read_bytes(), b"base save")


if __name__ == "__main__":
    unittest.main()
