#!/usr/bin/env python3
"""Extract module/code/sub-fault facts from the privately supplied guide scan.

Inputs are Poppler bbox XML and 40-dpi grayscale PGM pages of the same PDF.
Table rules determine cell boundaries; OCR ambiguities go to a review report.
The PDF, extracted catalog and repair prose are not committed to the repository.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET

FAMILIES = {
    'cr2': (33,44), 'cr3': (47,69), 'egs': (71,82), 'ewm': (85,87),
    'abs': (91,94), 'esp': (96,113), 'airbag': (117,121),
    'alarm': (123,125), 'ki': (127,130), 'radio': (132,133),
    'park': (135,136), 'wsp': (138,138), 'zv': (140,141),
    'hzr': (145,152), 'zhe': (154,158), 'zuh': (160,163),
}
NS = {'x':'http://www.w3.org/1999/xhtml'}


def groups(values):
    out=[]
    for v in values:
        if not out or v>out[-1][-1]+1:out.append([int(v)])
        else:out[-1].append(int(v))
    return out


def normalize_code(raw,family):
    if raw.upper()=='CODE':return None
    value=raw.strip('|[]():;.,~_-').upper().replace('O','0').replace('I','1').replace('L','1').replace(' ','')
    if family in ('cr2','cr3','egs','ewm'):
        if re.fullmatch(r'[0-3][0-9A-F]{3}',value):value='P'+value
        return value if re.fullmatch(r'P[0-3][0-9A-F]{3}',value) else None
    if family=='abs':
        if re.fullmatch(r'[0-3][0-9A-F]{3}',value):value='C'+value
        return value if re.fullmatch(r'C[0-3][0-9A-F]{3}',value) else None
    if family=='airbag':return value if re.fullmatch(r'[0-9]{1,2}',value) else None
    if family=='radio' and re.fullmatch(r'N[0-9A-F]{4}',value):return value
    if family=='esp':return value if re.fullmatch(r'[0-9A-F]{4}',value) else None
    if family in ('zhe','zuh'):return value if re.fullmatch(r'[0-9]{5}',value) else None
    if value.startswith('8') and len(value)==5:value='B'+value[1:]
    return value if re.fullmatch(r'B[0-3][0-9A-F]{3}',value) else None


def cell_text(words,left,right,top,bottom):
    chosen=[w for w in words if left<(w['x0']+w['x1'])/2<right and top<(w['y0']+w['y1'])/2<bottom]
    lines=[]
    for w in sorted(chosen,key=lambda w:(w['y0'],w['x0'])):
        if not lines or abs(w['y0']-lines[-1][0]['y0'])>.004:lines.append([w])
        else:lines[-1].append(w)
    return ' '.join(' '.join(w['text'] for w in sorted(line,key=lambda w:w['x0'])) for line in lines).strip()


def extract(xml,images,ocr=None,row_keys=None):
    import numpy as np
    pages=ET.parse(xml).findall('.//x:page',NS);records=[];review=[]
    for family,(first,last) in FAMILIES.items():
        for number in range(first,last+1):
            page=pages[number-1];pw=float(page.get('width'));ph=float(page.get('height'))
            words=[{'text':w.text or '', 'x0':float(w.get('xMin'))/pw,'x1':float(w.get('xMax'))/pw,
                    'y0':float(w.get('yMin'))/ph,'y1':float(w.get('yMax'))/ph} for w in page.findall('.//x:word',NS)]
            code_words=words+(ocr or {}).get(str(number),[])
            joined=[]
            for w in code_words:
                if w['text'].upper() in ('P','B','C','N','8') and w['x0']<.15:
                    following=[v for v in code_words if abs(v['y0']-w['y0'])<.004 and 0<=v['x0']-w['x1']<.014]
                    if following:
                        v=min(following,key=lambda v:v['x0'])
                        if re.fullmatch(r'[0-9OIl]{4}',v['text']):joined.append({**w,'text':w['text']+v['text'],'x1':v['x1']})
            candidates=[w for w in code_words+joined if .02<w['x0']<.17 and .08<w['y0']<.90 and normalize_code(w['text'],family) and (family!='airbag' or w['x0']<.13)]
            image=(images/f'page-{number:03}.pgm').read_bytes().split(b'\n',3)
            width,height=map(int,image[1].split());a=np.frombuffer(image[3],dtype=np.uint8).reshape(height,width)
            horizontal=(a[:,int(width*.08):int(width*.88)]<240).mean(axis=1)
            rules=[sum(g)/len(g) for g in groups(np.where(horizontal>.68)[0])]
            if not candidates and str(number) in (row_keys or {}):candidates=[{'text':row_keys[str(number)][0][0],'x0':.08,'x1':.13,'y0':.15,'y1':.16}]
            if not candidates:continue
            if str(number) in (row_keys or {}):
                keys=row_keys[str(number)]
                # Numeric sub-fault column stays legible where the book spine
                # obscures code letters. Require an exact checked row sequence.
                numbers=[w for w in words if re.fullmatch(r'\d{3}',w['text']) and .1<w['x0']<.25]
                modes=collections.Counter(round(w['x0']*100) for w in numbers)
                column=modes.most_common(1)[0][0]/100
                anchors=sorted([w for w in numbers if abs(w['x0']-column)<.012],key=lambda w:w['y0'])
                if [int(w['text']) for w in anchors]!=[sub for _,sub in keys]:raise ValueError(f'Page {number}: row identities do not align with scan')
                centers=[(w['y0']+w['y1'])/2*height for w in anchors]
                boundaries=[max(v for v in rules if v<centers[0]-1)]
                for left,right in zip(centers,centers[1:]):
                    choices=[v for v in rules if left+1<v<right-1]
                    boundaries.append(min(choices,key=lambda v:abs(v-(left+right)/2)) if choices else (left+right)/2)
                boundaries.append(min(v for v in rules if v>centers[-1]+1))
                template=min(candidates,key=lambda w:w['y0'])
                candidates=[{**template,'text':code,'sub':sub,'y0':anchors[i]['y0'],'y1':anchors[i]['y1'],'bounds':(boundaries[i],boundaries[i+1])} for i,(code,sub) in enumerate(keys)]
            scan=a[max(0,int(min(w['y0'] for w in candidates)*height)-2):min(height,int(max(w['y1'] for w in candidates)*height)+2)]
            q=np.maximum.reduce([np.roll(scan<245,j,axis=1) for j in (-1,0,1)]).mean(axis=0)
            threshold=max(.65,float(q[int(width*.15):int(width*.75)].max())-.06)
            vertical=[sum(g)/len(g)/width for g in groups(np.where(q>threshold)[0]) if len(g)<=6]
            seen=set()
            for w in candidates:
                yc=(w['y0']+w['y1'])/2*height
                above=[v for v in rules if v<yc-1];below=[v for v in rules if v>yc+1]
                if not above or not below:
                    review.append({'family':family,'page':number,'raw':w['text'],'issue':'No row boundary'});continue
                top,bottom=w.get('bounds',(max(above),min(below)))
                identity=(round(top),normalize_code(w['text'],family))
                if identity in seen:continue
                seen.add(identity)
                splits=[x for x in vertical if .30<x<.72]
                if not splits:
                    review.append({'family':family,'page':number,'raw':w['text'],'issue':'No description column'});continue
                detail=max(splits)
                starts=[x for x in vertical if w['x1']+.005<x<detail-.08]
                if not starts:
                    review.append({'family':family,'page':number,'raw':w['text'],'issue':'No component column'});continue
                component=max(starts)
                label=cell_text(words,component+.003,detail-.003,top/height,bottom/height)
                explanation=cell_text(words,detail+.003,min(.91,max(vertical+[.89])),top/height,bottom/height)
                # Retain concise fault meaning, not the book's full repair procedure.
                meaning=re.split(r'\b(?:Inspect|Check|Replace|Refer|a\.)\b',explanation,maxsplit=1)[0].strip()
                meaning=re.split(r'(?<=[.!?])\s',meaning,maxsplit=1)[0].strip()
                code=normalize_code(w['text'],family)
                numeric=cell_text(words,w['x1']+.003,component-.003,top/height,bottom/height)
                tokens=numeric.split();sub=w.get('sub')
                if sub is None and family not in ('egs','abs','esp','alarm','zhe','zuh') and tokens and re.fullmatch(r'\d{1,3}',tokens[0]):sub=int(tokens[0])
                record={'family':family,'code':code,'subFault':sub,'label':label,'meaning':meaning[:320],
                        'rowTop':round(top,2),'rowBottom':round(bottom,2),'ocr':w.get('confidence'),'pdfPage':number,'rawCode':w['text'],'columns':numeric,'source':'Ord 2010 / T1N guide'}
                if not label or len(label)>260 or bottom-top>height*.5:
                    review.append({**record,'issue':'Review extracted cell text'})
                records.append(record)
    return records,review


def catalogs(rows,reviewed,source_sha,issues=()):
    """Publish only resolved row identities; a second OCR pass is not authority."""
    for issue in issues:
        page=issue.get('pdfPage',issue.get('page'));raw=issue.get('rawCode',issue.get('raw'))
        key=f"{issue['family']}|{page}|{issue.get('code')}|{issue.get('subFault')}"
        ignored=f"{issue['family']}|{page}|{raw}"
        if key not in reviewed.get('corrections',{}) and ignored not in reviewed.get('ignored',{}):raise ValueError('Unresolved source extraction issue: '+ignored)
    grouped=collections.defaultdict(list)
    for row in rows:grouped[(row['family'],row['pdfPage'],row['rowTop'])].append(row)
    selected=[]
    for (family,page,top),items in grouped.items():
        codes={r['code'] for r in items};key=f'{family}|{page}|{top}'
        decision=reviewed.get('rows',{}).get(key)
        if len(codes)>1 and decision is None:raise ValueError('Unresolved code identity: '+key)
        keep=set(decision or codes)
        if not keep<=codes:raise ValueError('Reviewed code does not exist in source row: '+key)
        selected.extend(r for r in items if r['code'] in keep)
    files={};counts={}
    for family in FAMILIES:
        entries={}
        for row in selected:
            if row['family']!=family:continue
            item={k:row[k] for k in ['code','subFault','label','meaning','pdfPage']}
            key=f"{family}|{row['pdfPage']}|{row['code']}|{row['subFault']}"
            item.update(reviewed.get('corrections',{}).get(key,{}))
            row_key=f"{family}|{row['pdfPage']}|{row['rowTop']}|{row['code']}|{row['subFault']}"
            item.update(reviewed.get('corrections',{}).get(row_key,{}))
            if re.fullmatch(r'[a-h]\.',item['meaning']):item['meaning']=''
            if family=='egs' and item['code'] in reviewed.get('egsSymptoms',{}):
                item['subFault']=reviewed['egsSymptoms'][item['code']]
                item['subFaultSource']='EGS52 CBF 2013-10-14 / ENV_SYMPTOM_ID'
            if not item['label'] or len(item['label'])>260:raise ValueError('Unresolved label: '+key)
            tokens=row['columns'].replace('O','0').split()
            aliases=[]
            if family in ('hzr','zv'):
                match=re.search(r'\b(9[0-9A-F]{3})\s+([0-9A-F]{2})\b',' '.join(tokens))
                if match:aliases=[{'system':'Dodge DRBIII','code':match[1],'subFault':match[2]}]
            elif family=='radio':
                aliases=[{'system':'Dodge DRBIII','code':v} for v in tokens if re.fullmatch(r'[0-9]{4}',v)]
            elif family in ('zhe','zuh'):
                numeric=[v for v in tokens if re.fullmatch(r'[0-9]{2}',v)]
                if len(numeric)==2:aliases=[{'system':'Dodge DRBIII','code':numeric[0],'subFault':numeric[1]}]
            if aliases:item['aliases']=aliases
            identity=(item['code'],item['subFault'],item['pdfPage'])
            if identity in entries and entries[identity]!=item:raise ValueError('Conflicting reference identity: '+str(identity))
            entries[identity]=item
        records=sorted(entries.values(),key=lambda r:(r['code'],-1 if r['subFault'] is None else r['subFault']))
        files['dtc-catalog-'+family+'.json']={'schemaVersion':1,'family':family,
            'source':{'title':'The Complete Sprinter Fault Code Guide','edition':'2010 / North America / T1N 2000–2006','sha256':source_sha},
            'records':records}
        counts[family]={'codes':len({r['code'] for r in records}),'entries':len(records)}
    return files,counts


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--xml',required=True,type=Path)
    ap.add_argument('--images',required=True,type=Path);ap.add_argument('--output',required=True,type=Path)
    ap.add_argument("--ocr",type=Path)
    ap.add_argument("--row-keys",type=Path,help="Visually checked code/sub-fault row identities for ambiguous scan pages")
    ap.add_argument('--catalogs',type=Path,help='Publish reviewed module JSON to this private SD asset folder')
    ap.add_argument('--reviewed',type=Path,help='Checked code identities and cell corrections')
    ap.add_argument('--source-pdf',type=Path)
    args=ap.parse_args();rows,review=extract(args.xml,args.images,json.loads(args.ocr.read_text()) if args.ocr else None,json.loads(args.row_keys.read_text()) if args.row_keys else None);args.output.mkdir(exist_ok=True,parents=True)
    for name,data in [('extracted.json',rows),('review.json',review)]:
        (args.output/name).write_text(json.dumps(data,ensure_ascii=False,indent=2)+'\n')
    if args.catalogs:
        if not args.reviewed or not args.source_pdf:raise ValueError('Publishing requires reviewed identities and the exact source PDF')
        checked=json.loads(args.reviewed.read_text());sha=hashlib.sha256(args.source_pdf.read_bytes()).hexdigest()
        if checked.get('sourceSha256')!=sha:raise ValueError('Reviewed corrections belong to another source edition')
        files,counts=catalogs(rows,checked,sha,review);args.catalogs.mkdir(exist_ok=True,parents=True)
        for name,data in files.items():
            body=(json.dumps(data,ensure_ascii=False,separators=(',',':'))+'\n').encode()
            if len(body)>131072:raise ValueError('Module catalog exceeds SD response bound: '+name)
            (args.catalogs/name).write_bytes(body)
        (args.catalogs/'catalog-coverage.json').write_text(json.dumps(counts,indent=2)+'\n')
        print('Published catalog coverage:',json.dumps(counts))
    print(json.dumps({'rows':len(rows),'byModule':dict(collections.Counter(r['family'] for r in rows)),'review':len(review)},indent=2))


if __name__=='__main__':main()
