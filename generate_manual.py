import os
import subprocess
import sys
import pymupdf

HTML_OUTPUT_PATH = r"c:\Users\Risidu\Desktop\hela\manual.html"
PDF_OUTPUT_PATH = r"c:\Users\Risidu\Desktop\hela\HELA_Engine_Official_User_Manual.pdf"

def generate_pdf():
    print("[1/2] Printing HTML to PDF using Microsoft Edge Headless...")
    edge_path = r"C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
    if not os.path.exists(edge_path):
        edge_path = r"C:\Program Files\Microsoft\Edge\Application\msedge.exe"

    cmd = [
        edge_path,
        "--headless",
        "--disable-gpu",
        "--run-all-compositor-stages-before-draw",
        f"--print-to-pdf={PDF_OUTPUT_PATH}",
        "--no-pdf-header-footer",
        HTML_OUTPUT_PATH
    ]
    result = subprocess.run(cmd, capture_output=True, text=True)
    print(f"Edge exit code: {result.returncode}")

    if not os.path.exists(PDF_OUTPUT_PATH):
        print("ERROR: PDF was not generated!")
        sys.exit(1)

    print("[2/2] Inspecting generated PDF with PyMuPDF...")
    doc = pymupdf.open(PDF_OUTPUT_PATH)
    page_count = len(doc)
    file_size_kb = os.path.getsize(PDF_OUTPUT_PATH) / 1024.0
    print(f"SUCCESS! Generated PDF: {PDF_OUTPUT_PATH}")
    print(f"Total Pages: {page_count}")
    print(f"File Size: {file_size_kb:.1f} KB")

if __name__ == "__main__":
    generate_pdf()
