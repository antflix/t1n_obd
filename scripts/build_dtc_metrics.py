#!/usr/bin/env python3
"""Extract related-reading plans from private references; never polls a vehicle.

Only title/catalog or explicit scan-reading matches become primary associations.
Other mentions are review candidates; external instrument tests stay separate.
"""
import argparse
import collections
import csv
from functools import lru_cache
import hashlib
import json
from pathlib import Path
import re
from import_dtc_guides import encoded, MAX_BYTES, FAMILIES, CODE

ROOT=Path(__file__).resolve().parents[1]
DEFAULT_RULES=ROOT/'data/dtc_metric_rules.json'
MODULES={'cr2':0,'abs':1,'egs':2,'hzr':3,'ewm':4,'ki':5}
READING=re.compile(r'\b(?:read|monitor|compare|display|view|observe|reading|readings|actual|desired|requested)\b')
SCANNER=re.compile(r'\b(?:drb\w*|scanner|scan tool|das)\b')
EXTERNAL=re.compile(r'\b(?:voltmeter|ohmmeter|multimeter|dvom|dmm|test light|backprobe|back probe|ohms|resistance|oscilloscope)\b')

def digest(value):return hashlib.sha256(encoded(value)).hexdigest()
@lru_cache(maxsize=4096)
def normal(text):
    text=re.sub(r'(?<=\w)-\s*\n\s*(?=\w)','',str(text))
    return re.sub(r'[^a-z0-9]+',' ',text.lower()).strip()

@lru_cache(maxsize=256)
def patterns(aliases):
    return tuple(re.compile(r'(?<![a-z0-9])'+re.escape(normal(a))+r'(?![a-z0-9])') for a in aliases)

def sensor_inventory(source=None):
    """Read literal IDs/labels from the canonical firmware visitor, not a second list.

    Dynamic raw bytes and variant-dependent arrays are intentionally not inferred.
    The current vocabulary targets literal CR2/EGS fields only.
    """
    source=source or (ROOT/'firmware/t1n_obd/30_modules.ino').read_text()
    visitor=source.split('template <typename Add> void forEachSensor(Add add){',1)[1]
    engine=visitor.split('if(activeModule==MOD_ENGINE){',1)[1].split('}else if(activeModule==MOD_ABS)',1)[0]
    egs=visitor.split('}else if(activeModule==MOD_EGS){',1)[1].split('\n  }',1)[0]
    inventory={}
    for family,body in [('cr2',engine),('egs',egs)]:
        for metric,label in re.findall(r'add\("([A-Za-z0-9_]+)","([^"]+)"',body):
            inventory[(family,metric)]={'module':MODULES[family],'id':metric,'label':label}
    if not inventory:raise ValueError('Canonical sensor inventory is empty')
    return inventory

def validate_rules(rules,inventory):
    if rules.get('schemaVersion')!=1 or rules.get('maxMetrics')!=8:raise ValueError('Unsupported metric rules')
    seen=set()
    for rule in rules['rules']:
        if rule['id'] in seen:raise ValueError('Duplicate metric concept')
        seen.add(rule['id'])
        if not rule['aliases'] or any(not normal(a) for a in rule['aliases']):raise ValueError('Empty metric alias')
        for section in ['metrics','supporting','context']:
            for family,ids in rule.get(section,{}).items():
                if len(ids)!=len(set(ids)):raise ValueError('Duplicate metric in group')
                for metric in ids:
                    if (family,metric) not in inventory:raise ValueError('Unknown canonical sensor: '+family+':'+metric)
    return rules

def validate_selector(family,selector):
    if selector is None:return
    kind='cr2-mask' if family=='cr2' else 'egs-symptom' if family=='egs' else None
    values=selector.get('values',[])
    if not kind or selector.get('kind')!=kind or selector.get('verified')is not True or not values or any(type(v)is not int or not 0<=v<=255 or family=='cr2' and (v==0 or v&(v-1)) for v in values):
        raise ValueError('Invalid reviewed sub-fault selector')

def documents(procedure,variant=None):
    yield 'catalog' if procedure.get('_catalog') else 'title',None,variant or procedure.get('title','')
    for cause in procedure.get('possibleCauses',[]):yield 'cause',None,cause
    for step in procedure.get('steps',[]):
        # Display text excludes repeated branch/page-header text where possible.
        for paragraph in re.split(r'\n\s*\n|(?<=[.?!])\s+',step.get('text','')):
            yield 'step',step['number'],paragraph

def extract(procedure,rules,inventory,variant=None):
    family=procedure['family'];matches=[];external=[];unavailable=[];metrics={};candidates=[]
    docs=[(field,step,normal(text)) for field,step,text in documents(procedure,variant)]
    for rule in rules['rules']:
        aliases=patterns(tuple(rule['aliases']))
        exclusions=patterns(tuple(rule.get('excludeAliases',[])))
        evidence=[];weak=[]
        for field,step,normalized in docs:
            excluded=[span for p in exclusions for span in p.finditer(normalized)]
            for pattern in aliases:
                for found in pattern.finditer(normalized):
                    if any(e.start()<=found.start() and e.end()>=found.end() for e in excluded):continue
                    local=normalized[max(0,found.start()-110):found.end()+110]
                    ref={'field':field,'concept':rule['id']}
                    if procedure.get('sourceId'):ref['sourceId']=procedure['sourceId']
                    if procedure.get('_catalogPage') is not None:ref['pdfPage']=procedure['_catalogPage']
                    if step is not None:ref['step']=step
                    if field=='step' and EXTERNAL.search(local):
                        external.append(ref);continue
                    if field in ('title','catalog') or field=='step' and SCANNER.search(local) and READING.search(local):
                        evidence.append(ref)
                    else:weak.append(ref)
        # One compact source location per field/step/concept, never copied prose.
        unique=lambda rows:list({(r['field'],r.get('step'),r['concept']):r for r in rows}.values())
        evidence=unique(evidence);weak=unique(weak)
        if rule.get('ambiguous'):
            if evidence or weak:candidates.append({'concept':rule['id'],'evidence':unique(evidence+weak)[:4],'reason':'Term does not identify a specific supported measurement'})
            continue
        if not evidence:
            if weak:candidates.append({'concept':rule['id'],'evidence':weak[:4],'reason':'Mention without an explicit scanner reading or fault-heading association'})
            continue
        matches.append(rule['id']);unavailable.extend(rule.get('unavailable',[]))
        primary=rule['metrics'].get(family,[]);supporting=rule.get('supporting',{}).get(family,[]);context=rule['context'].get(family,[])
        if not primary and not supporting and not context and not rule.get('unavailable'):
            unavailable.append('No supported '+family+' readings configured for '+rule['id'])
        for role,ids in [('primary' if any(e['field'] in ('title','catalog') for e in evidence) else 'supporting',primary),('supporting',supporting),('context',context)]:
            for order,metric in enumerate(ids):
                record=metrics.setdefault(metric,{**inventory[(family,metric)],'role':role,'evidence':[],'concepts':[],'rank':({'primary':0,'supporting':1,'context':2}[role],order,metric)})
                if {'primary':0,'supporting':1,'context':2}[role]<{'primary':0,'supporting':1,'context':2}[record['role']]:record['role']=role;record['rank']=({'primary':0,'supporting':1,'context':2}[role],order,metric)
                record['evidence']=unique(record['evidence']+evidence)[:4]
                record['concepts']=sorted(set(record['concepts']+[rule['id']]))
    ordered=sorted(metrics.values(),key=lambda m:m['rank']);overflow=[m['id'] for m in ordered[rules['maxMetrics']:]]
    selected=[]
    for item in ordered[:rules['maxMetrics']]:selected.append({k:v for k,v in item.items() if k!='rank'})
    if any(m['role'] in ('primary','supporting') for m in selected):status='associated'
    elif selected:status='context-only'
    elif family not in {'cr2','egs'}:status='unsupported-module'
    elif unavailable:status='no-supported-reading'
    else:status='unmapped'
    return {'status':status,'reviewed':False,'metrics':selected,'concepts':sorted(set(matches)),
            'unavailable':sorted(set(unavailable)),'candidates':candidates,
            'externalTests':unique(external),'omittedMetricIds':overflow}

def build(files,rules,inventory=None):
    inventory=inventory if inventory is not None else sensor_inventory();validate_rules(rules,inventory)
    rules_sha=digest(rules);output={};procedures={};rows=[]
    library_issues={}
    for name,library in files.items():
        if name.startswith('dtc-library-'):
            for entry in library['variants']:library_issues[(library['family'],entry['sourceId'])]=entry.get('issues',[])
    def qualify(plan,issues):
        if any(re.search(r'extraction boundary|code association excluded|conflicting.*source',issue,re.I) for issue in issues):
            plan={**plan,'status':'review-required','metrics':[],'issues':issues}
        return plan
    for filename,procedure in sorted(files.items()):
        if re.fullmatch(r'dtc-[a-f0-9]{16}\.json',filename):
            if digest(procedure)[:16]!=filename[4:20]:raise ValueError('Procedure hash mismatch: '+filename)
            plan=extract(procedure,rules,inventory)
            plan=qualify(plan,library_issues.get((procedure['family'],procedure['sourceId']),[]))
            identity=(procedure['family'],procedure['sourceId']);procedures[identity]=(filename,procedure,plan)
            rows.append({'family':identity[0],'sourceId':identity[1],'file':filename,**plan})
    for family in sorted({key[0] for key in procedures}):
        plans=[{'sourceId':key[1],'procedureFile':file,'procedureSha256':digest(proc),'source':proc.get('source',{}),**plan} for key,(file,proc,plan) in sorted(procedures.items()) if key[0]==family]
        output['dtc-metrics-library-'+family+'.json']={'schemaVersion':1,'family':family,'rulesSha256':rules_sha,'procedures':plans}
    code_keys={(data['family'],data['code']) for name,data in files.items() if name.startswith('dtc-guide-')}
    catalogs={data['family']:data for name,data in files.items() if name.startswith('dtc-catalog-')}
    for family,catalog in catalogs.items():
        code_keys.update((family,row['code']) for row in catalog['records'])
    code_rows=[]
    for family,code in sorted(code_keys):
        if family not in FAMILIES or not CODE.fullmatch(code):raise ValueError('Invalid metric index identity')
        guide=files.get('dtc-guide-'+family+'-'+code+'.json');catalog=catalogs.get(family);variants=[];general=[]
        if guide:
            for entry in guide['variants']:
                validate_selector(family,entry.get('selector'))
                file,proc,_=procedures[(family,entry['sourceId'])]
                if entry['file']!=file or entry['sha256']!=digest(proc):raise ValueError('Guide/procedure provenance mismatch')
                # Each alias gets its own heading: shared steps cannot collapse distinct fault conditions.
                plan=qualify(extract(proc,rules,inventory,entry['variant']),entry.get('issues',[]))
                variants.append({'variant':entry['variant'],'selector':entry.get('selector'),'sourceId':entry['sourceId'],'procedureFile':file,'procedureSha256':digest(proc),'issues':entry.get('issues',[]),**plan})
        for row in (catalog or {}).get('records',[]):
            if row['code']!=code:continue
            synthetic={'_catalog':True,'_catalogPage':row.get('pdfPage'),'family':family,'title':row['label']+' '+(row.get('definitionMeaning') or row.get('meaning') or ''),'steps':[]}
            plan=extract(synthetic,rules,inventory)
            notes=row.get('notes',[])
            conflict=bool(row.get('definitionMeaning') and row.get('meaning') and row['definitionMeaning']!=row['meaning'] and any(re.search('differs|guide says',note,re.I) for note in notes))
            sub=row.get('subFault');kind='cr2-mask' if family=='cr2' else 'egs-symptom' if family=='egs' else None
            selector={'kind':kind,'values':[sub],'verified':True} if kind and type(sub)is int and 0<=sub<=255 and (family!='cr2' or sub>0 and sub&(sub-1)==0) else None
            general.append({'selector':selector,'subFault':sub,'pdfPage':row.get('pdfPage'),'referenceConflict':conflict,'notes':notes,**plan})
        index={'schemaVersion':1,'family':family,'code':code,'rulesSha256':rules_sha,
               'guideSha256':digest(guide) if guide else None,'catalogSha256':digest(catalog) if catalog else None,
               'variants':variants,'catalogConditions':general}
        output['dtc-metrics-'+family+'-'+code+'.json']=index
        code_rows.append({'family':family,'code':code,'procedureVariants':len(variants),'catalogConditions':len(general),'associated':any(p['status']=='associated' for p in variants+general)})
    for name,value in output.items():
        if len(encoded(value))>MAX_BYTES:raise ValueError('Metric asset exceeds existing 128 KiB limit: '+name)
    rows.sort(key=lambda row:(row['family'],row['sourceId']))
    counts=collections.Counter(row['status'] for row in rows)
    report={'schemaVersion':1,'rulesSha256':rules_sha,'canonicalSensors':len(inventory),'procedures':len(rows),'codeIndexes':len(code_rows),
            'procedureStatus':dict(sorted(counts.items())),'codesWithRelatedReadings':sum(c['associated'] for c in code_rows),
            'files':len(output),'largestBytes':max((len(encoded(v)) for v in output.values()),default=0),'codes':code_rows,'review':rows}
    return output,report

def build_folder(folder,output,rules_path=DEFAULT_RULES,catalog_folder=None):
    if folder.resolve()==output.resolve():raise ValueError('Mapping output must be separate from references')
    files={p.name:json.loads(p.read_text()) for p in folder.glob('dtc-*.json') if re.fullmatch(r'dtc-(?:[a-f0-9]{16}|guide-[a-z0-9]+-[A-Z0-9]+|catalog-[a-z0-9]+|library-[a-z0-9]+)\.json',p.name)}
    if catalog_folder:
        for p in Path(catalog_folder).glob('dtc-catalog-*.json'):
            value=json.loads(p.read_text())
            if p.name in files and files[p.name]!=value:raise ValueError('Conflicting catalog revisions: '+p.name)
            files[p.name]=value
    if not files:raise ValueError('No imported references')
    rules=json.loads(Path(rules_path).read_text());assets,report=build(files,rules)
    output.mkdir(parents=True,exist_ok=True)
    for name,value in assets.items():(output/name).write_bytes(encoded(value))
    for previous in output.glob('dtc-metrics-*.json'):
        if previous.name not in assets:previous.unlink()
    (output/'metric-review-report.json').write_bytes(encoded(report))
    with (output/'metric-coverage.csv').open('w',newline='') as stream:
        writer=csv.writer(stream);writer.writerow(['module','procedure','status','primary','supporting','context','review_candidates','unavailable'])
        for row in report['review']:
            writer.writerow([row['family'],row['sourceId'],row['status']]+['; '.join(m['id'] for m in row['metrics'] if m['role']==role) for role in ['primary','supporting','context']]+['; '.join(c['concept'] for c in row['candidates']),'; '.join(row['unavailable'])])
    return report

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--references',required=True,type=Path);ap.add_argument('--output',required=True,type=Path);ap.add_argument('--rules',type=Path,default=DEFAULT_RULES);ap.add_argument('--catalogs',type=Path)
    args=ap.parse_args()
    if args.references.resolve()==args.output.resolve():raise SystemExit('Keep mapping output separate from original references')
    report=build_folder(args.references,args.output,args.rules,args.catalogs)
    print(json.dumps({k:v for k,v in report.items() if k not in ('codes','review')},indent=2))
if __name__=='__main__':main()
