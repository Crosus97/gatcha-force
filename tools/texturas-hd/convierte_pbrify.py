#!/usr/bin/env python3
"""Convierte 4x-PBRify_UpscalerSPANV4.pth (CC0-1.0, https://github.com/Kim2091/PBRify_Remix) al formato de ncnn.

  convierte_pbrify.py modelo.pth carpeta_de_salida      (necesita torch, spandrel y pnnx)
"""
import hashlib
import os
import subprocess
import sys

import spandrel
import torch

SHA256 = "d1f1fa1af7a5ab23fcf143e75aac4951e6c52d56bf77d9ccd4d004a4831d0461"

if len(sys.argv) != 3:
    raise SystemExit(__doc__)
source, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
if hashlib.sha256(open(source, "rb").read()).hexdigest() != SHA256:
    raise SystemExit("El modelo no es el esperado")
os.makedirs(out, exist_ok=True)
model = spandrel.ModelLoader().load_from_file(source).model.eval()
script = os.path.join(out, "pbrify-span-x4.pt")
torch.jit.trace(model, torch.rand(1, 3, 64, 64)).save(script)
import pnnx  # el programa va dentro del paquete
program = next(os.path.join(r, f) for r, _, n in os.walk(os.path.dirname(pnnx.__file__)) for f in n
               if f in ("pnnx", "pnnx.exe"))
subprocess.run([program, script, "inputshape=[1,3,64,64]"], check=True, cwd=out)
