#!/usr/bin/env python3
"""Second OCR pass on the guide's code columns (development machine only).

Requires PyMuPDF and Tesseract. Results are evidence for review, never an
automatic replacement for conflicting code identities in the original scan.
"""
import argparse
import concurrent.futures
import csv
import io
import json
import os
from pathlib import Path
import subprocess
from import_fault_catalog import FAMILIES


def main():
    import pymupdf
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('pdf',type=Path);ap.add_argument('--output',required=True,type=Path)
    ap.add_argument('--tesseract',default='tesseract');ap.add_argument('--tessdata',type=Path)
    args=ap.parse_args();doc=pymupdf.open(args.pdf)
    env={**os.environ,'OMP_THREAD_LIMIT':'1'}
    def recognize(job):
        number,pgm,width,height,clip,media,crop=job
        command=[args.tesseract,'stdin','stdout','--psm','6']
        if args.tessdata:command+=['--tessdata-dir',str(args.tessdata)]
        command+=['tsv']
        result=subprocess.run(command,input=pgm,capture_output=True,env=env,check=True)
        words=[]
        for row in csv.DictReader(io.StringIO(result.stdout.decode()),delimiter='\t'):
            if int(row['level'])!=5 or not row.get('text','').strip():continue
            x,y,w,h=(int(row[k]) for k in ['left','top','width','height'])
            words.append({'text':row['text'],'confidence':float(row['conf']),
                'x0':(x/3+clip.x0+crop.x0)/media.width,'x1':((x+w)/3+clip.x0+crop.x0)/media.width,
                'y0':(y/3+clip.y0+crop.y0)/media.height,'y1':((y+h)/3+clip.y0+crop.y0)/media.height})
        return str(number),words
    # MuPDF rendering stays on one thread; only bounded OCR subprocesses run in parallel.
    jobs=[]
    with concurrent.futures.ThreadPoolExecutor(max_workers=2) as pool:
        for number in sorted({n for a,b in FAMILIES.values() for n in range(a,b+1)}):
            page=doc[number-1];width,height=page.rect.width,page.rect.height
            clip=pymupdf.Rect(width*.02,height*.08,width*.235,height*.90)
            pix=page.get_pixmap(matrix=pymupdf.Matrix(3,3),colorspace=pymupdf.csGRAY,clip=clip)
            pgm=f'P5\n{pix.width} {pix.height}\n255\n'.encode()+pix.samples
            jobs.append(pool.submit(recognize,(number,pgm,width,height,clip,page.mediabox,page.cropbox)))
        data=dict(job.result() for job in jobs)
    args.output.parent.mkdir(exist_ok=True,parents=True);args.output.write_text(json.dumps(data)+'\n')
    print('Code-column OCR pages:',len(data))


if __name__=='__main__':main()
