#!/usr/bin/env python3
"""
Tripod Inpainting Script
Usage: python3 inpaint_tripod.py <source_image> <mask_image> <output_image>

Uses Stable Diffusion inpainting to remove tripods from 360 panoramas.
"""

import sys
import os
import torch
from diffusers import StableDiffusionInpaintPipeline
from PIL import Image
import numpy as np

def main():
    if len(sys.argv) != 4:
        print("Usage: python3 inpaint_tripod.py <source_image> <mask_image> <output_image>")
        sys.exit(1)
    
    src_path = sys.argv[1]
    mask_path = sys.argv[2]
    out_path = sys.argv[3]
    
    print(f"Loading source: {src_path}")
    print(f"Loading mask: {mask_path}")
    
    # Load image and mask
    image = Image.open(src_path).convert("RGB")
    mask = Image.open(mask_path).convert("L")
    
    # Ensure mask is same size as image
    if mask.size != image.size:
        mask = mask.resize(image.size, Image.LANCZOS)
    
    # Load model (free: runwayml/stable-diffusion-v1.5-inpainting)
    print("Loading Stable Diffusion Inpainting model...")
    pipe = StableDiffusionInpaintPipeline.from_pretrained(
        "runwayml/stable-diffusion-v1.5-inpainting",
        torch_dtype=torch.float16
    )
    
    # Use CPU if no GPU available
    if torch.cuda.is_available():
        pipe = pipe.to("cuda")
        print("Using GPU")
    else:
        pipe = pipe.to("cpu")
        print("Using CPU (slower but works)")
    
    # Run inpainting
    print("Inpainting... (this may take a minute)")
    result = pipe(
        prompt="clean panoramic landscape without tripod",
        image=image,
        mask_image=mask
    ).images[0]
    
    # Save result
    result.save(out_path)
    print(f"Saved result to: {out_path}")

if __name__ == "__main__":
    main()
