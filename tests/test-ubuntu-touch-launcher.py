#!/usr/bin/env python3
"""Execute the real UT shell launcher with a synthetic packaged app."""
import os, subprocess, tempfile, unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parent.parent
class LauncherTest(unittest.TestCase):
 def setUp(self):
  self.temp=tempfile.TemporaryDirectory(); self.root=Path(self.temp.name); self.home=self.root/'home'; self.app=self.root/'click'; (self.app/'bin').mkdir(parents=True)
  self.binary=self.app/'bin/lightning-matrix'; self.binary.write_text("#!/bin/sh\nprintf '%s\\n' \"$XDG_DATA_HOME\" \"$XDG_CONFIG_HOME\" \"${LIGHTNING_TELEMETRY:-off}\" \"${LIGHTNING_OTEL_ENDPOINT:-unset}\" \"${RUST_LOG:-unset}\" \"$@\"\n".replace('\\n','\n').replace('\"','"')); self.binary.chmod(0o755)
  self.env={k:v for k,v in os.environ.items() if k not in ['APP_ID','LIGHTNING_TELEMETRY','LIGHTNING_OTEL_ENDPOINT','RUST_LOG']};self.env.update(HOME=str(self.home),APP_DIR=str(self.app),APP_ID='example.lightning_lightning_1.2')
 def tearDown(self):self.temp.cleanup()
 def run_launcher(self):return subprocess.run(['/bin/sh',str(ROOT/'packaging/ubuntu-touch/launch.sh'),'synthetic-argument'],env=self.env,capture_output=True,text=True)
 def test_namespace_and_arguments(self):
  r=self.run_launcher();self.assertEqual(r.returncode,0,r.stderr);self.assertEqual(r.stdout.splitlines(),[str(self.home/'.local/share/example.lightning'),str(self.home/'.config/example.lightning'),'off','unset','unset','--backend=rust','synthetic-argument'])
 def test_valid_telemetry_without_newline(self):
  config=self.home/'.config/example.lightning';config.mkdir(parents=True);(config/'telemetry.env').write_text('LIGHTNING_TELEMETRY=1\nLIGHTNING_OTEL_ENDPOINT=http://127.0.0.1:4318\nRUST_LOG=matrix_sdk=warn')
  r=self.run_launcher();self.assertEqual(r.returncode,0,r.stderr);self.assertEqual(r.stdout.splitlines()[2:5],['1','http://127.0.0.1:4318','matrix_sdk=warn'])
 def test_parser_does_not_execute_or_accept_invalid_values(self):
  config=self.home/'.config/example.lightning';config.mkdir(parents=True);marker=self.root/'executed';(config/'telemetry.env').write_text('LIGHTNING_TELEMETRY=0\nLIGHTNING_OTEL_ENDPOINT=file:///private\nRUST_LOG=$(touch '+str(marker)+')\nPATH=evil\n')
  r=self.run_launcher();self.assertEqual(r.returncode,0,r.stderr);self.assertFalse(marker.exists());self.assertEqual(r.stdout.splitlines()[2:5],['off','unset','unset'])
 def test_missing_executable_is_clear(self):
  self.binary.unlink();r=self.run_launcher();self.assertEqual(r.returncode,1);self.assertIn('packaged executable missing',r.stderr)
if __name__=='__main__':unittest.main()
