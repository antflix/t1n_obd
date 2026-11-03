#!/usr/bin/env python3
"""Import the four-manual JSON package into bounded, private SD references.

Only reads JSON from the archive. Never executes supplied scripts or infers
numeric codes/sub-faults from diagnostic titles. All original branches survive.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import re
import zipfile
from import_dtc_guides import encoded, SCHEMA, MAX_BYTES, FAMILIES, CODE

MANUALS=('chassis','transmission','powertrain','body')
CATEGORIES={'BRAKES (CAB)':'abs','TRANSMISSION - NAG1':'egs','SHIFT LEVER ASSEMBLY':'ewm',
 'DRIVEABILITY - DIESEL':'cr2','AIRBAG':'airbag','CABIN HEATER':'zhe','HEATING & A/C':'hzr',
 'INSTRUMENT CLUSTER':'ki','POWER DOOR LOCKS/RKE':'zv','VEHICLE THEFT/SECURITY':'alarm'}
COMMUNICATION={'ANTILOCK BRAKE':'abs','TRANSMISSION CONTROL MODULE':'egs','SHIFTER ASSEMBLY':'ewm',
 'AIRBAG CONTROL MODULE':'airbag','AUTOMATIC TEMPERATURE CONTROL':'hzr','CABIN HEATER MODULE':'zhe',
 'CENTRAL TIMER MODULE':'zv','ENGINE CONTROL MODULE':'cr2','HEATER BOOSTER MODULE':'zuh',
 'INSTRUMENT CLUSTER':'ki','SECURITY SYSTEM MODULE':'alarm','SENTRY KEY REMOTE ENTRY MODULE':'wsp'}

def module_family(procedure):
    if procedure['category']=='COMMUNICATION':
        matches=[family for title,family in COMMUNICATION.items() if title in procedure['title']]
        if len(matches)!=1:raise ValueError('Unclassified communication reference: '+procedure['id'])
        return matches[0]
    if procedure['category']=='POWER DOOR LOCKS/RKE' and 'SKREEM' in procedure['title']:return 'wsp'
    try:return CATEGORIES[procedure['category']]
    except KeyError:raise ValueError('Unclassified category: '+procedure['category'])

def alias_codes(alias):
    return set(re.findall(r'\b([PCBU])\s*-?\s*([0-9A-F]{4})\b',alias.upper()))

def code_strings(alias):return {a+b for a,b in alias_codes(alias)}

def convert_package(raw,reviewed=None):
    package_sha=hashlib.sha256(raw).hexdigest();reviewed=reviewed or {}
    if reviewed and reviewed.get('packageSha256')!=package_sha:raise ValueError('Reviewed mappings belong to another package')
    with zipfile.ZipFile(__import__('io').BytesIO(raw)) as archive:
        docs=[]
        for manual in MANUALS:
            info=archive.getinfo('sprinter_dtc/'+manual+'.json')
            if info.file_size>8*1024*1024:raise ValueError('Input document exceeds bound')
            doc=json.loads(archive.read(info))
            if doc.get('schema_version')!='1.0' or doc.get('manual')!=manual:raise ValueError('Invalid manual schema')
            docs.append(doc)
    files={};libraries=collections.defaultdict(list);indexes=collections.defaultdict(list)
    review=[];seen=set();step_count=0;route_counts=collections.Counter();manual_counts={}
    selectors=reviewed.get('selectors',{});used_selectors=set()
    for doc in docs:
        manual_counts[doc['manual']]={'procedures':len(doc['procedures']),'steps':sum(len(p['steps']) for p in doc['procedures'])}
        for original in doc['procedures']:
            identity=original['id']
            if identity in seen:raise ValueError('Duplicate procedure ID: '+identity)
            seen.add(identity);family=module_family(original);issues=list(original.get('review_reasons',[]))
            issues+=reviewed.get('procedureNotes',{}).get(identity,[])
            if original.get('source_hash_sha256')!=doc['source_sha256'] or original.get('source_file')!=doc['source_filename']:raise ValueError('Procedure provenance mismatch: '+identity)
            raw_steps=original['steps'];numbers=[s['number'] for s in raw_steps]
            ids={s['id']:s['number'] for s in raw_steps}
            if not numbers or len(numbers)>64 or len(set(numbers))!=len(numbers) or any(type(n)is not int or n<1 for n in numbers) or len(ids)!=len(numbers):raise ValueError('Invalid steps: '+identity)
            if original['entry_step_id'] not in ids:raise ValueError('Invalid entry step')
            steps=[]
            for step in raw_steps:
                choices=[]
                if step.get('kind') not in ('decision','terminal_action'):raise ValueError('Unknown step kind')
                if step['kind']=='terminal_action' and step['choices']:raise ValueError('Terminal action has branch choices')
                if not isinstance(step.get('instructions'),str) or not isinstance(step.get('source_text'),str):raise ValueError('Invalid source instruction')
                if not step.get('source_pages') or any(type(page)is not int or not 1<=page<=doc['pdf_pages'] for page in step['source_pages']):raise ValueError('Invalid source page')
                if len(step['choices'])>8:raise ValueError('Too many step choices')
                for raw_choice in step['choices']:
                    target=raw_choice['next'];kind=target['type'];route_counts[kind]+=1
                    if not isinstance(raw_choice['label'],str) or not raw_choice['label'].strip():raise ValueError('Missing choice label')
                    choice={'label':raw_choice['label'],'text':target.get('instructions') or raw_choice.get('source_text') or ''}
                    if kind=='step':
                        number=target.get('step_number')
                        if target.get('step_id') not in ids or ids[target['step_id']]!=number:raise ValueError('Unresolved or mismatched step route: '+step['id'])
                        choice['target']=number
                    elif kind=='review':choice['unresolved']=True
                    elif kind!='result':raise ValueError('Unknown route type: '+kind)
                    if kind=='result' and not choice['text'].strip():raise ValueError('Empty terminal result')
                    choices.append(choice)
                if step.get('status')=='manual_review':issues.extend(step.get('review_reasons') or ['Step '+str(step['number'])+' requires manual review'])
                display=step['instructions']
                # Twenty airbag prerequisites occur after the source choices.
                # Keep that trailing source text visible before answering too.
                if step['choices']:
                    final=step['choices'][-1]['source_text'];at=step['source_text'].rfind(final)
                    if not final or at<0:raise ValueError('Cannot locate final branch in source text')
                    trailing=step['source_text'][at+len(final):].strip()
                    if trailing:display+='\n\n'+trailing
                steps.append({'number':step['number'],'kind':step['kind'],'text':display,
                  'sourceText':step['source_text'],'choices':choices,'sourcePages':step['source_pages'],
                  'status':step['status'],'reviewReasons':step.get('review_reasons',[]),'warnings':step.get('warnings',[])})
                step_count+=1
            procedure={'schemaVersion':SCHEMA,'family':family,'sourceId':identity,'verified':False,
              'title':original['title'],'aliases':original['aliases'],'entryStep':ids[original['entry_step_id']],
              'possibleCauses':original.get('possible_causes',[]),'conditions':original.get('conditions'),
              'source':{'manual':doc['manual'],'file':doc['source_filename'],'sha256':doc['source_sha256'],'pages':original['source_pages']},
              'steps':steps}
            digest=hashlib.sha256(encoded(procedure)).hexdigest();filename='dtc-'+digest[:16]+'.json'
            if filename in files:raise ValueError('Procedure identity collision')
            files[filename]=procedure
            base={'variant':reviewed.get('displayTitles',{}).get(identity,original['title']),'sourceId':identity,'file':filename,'sha256':digest,
              'stepCount':len(steps),'verified':False,'selector':None,'issues':sorted(set(issues)),
              'aliases':original['aliases'],'sourcePages':original['source_pages'],'sourceFile':doc['source_filename']}
            libraries[family].append(base)
            declared=set(original.get('dtc_codes',[]));found=set()
            blocked=reviewed.get('blockedCodes',{}).get(identity,[])
            for alias in dict.fromkeys(original['aliases']):
                for code in code_strings(alias):
                    found.add(code)
                    if not CODE.fullmatch(code):raise ValueError('Invalid source code')
                    if code in blocked:
                        review.append({'procedure':identity,'code':code,'issue':'Code association excluded after extraction boundary review'});continue
                    item={**base,'variant':alias};key=family+'|'+identity+'|'+alias
                    selector=selectors.get(key)
                    if selector:
                        if selector.get('verified')is not True or selector.get('kind')!=('cr2-mask' if family=='cr2' else 'egs-symptom' if family=='egs' else ''):raise ValueError('Invalid selector kind')
                        values=selector.get('values',[])
                        if not values or any(type(v)is not int or not 0<=v<=255 or family=='cr2' and (v==0 or v&(v-1)) for v in values):raise ValueError('Invalid selector value')
                        item['selector']=selector;used_selectors.add(key)
                    indexes[(family,code)].append(item)
            if found!=declared:raise ValueError('Declared code list differs from aliases: '+identity)
            if issues:review.append({'procedure':identity,'issues':sorted(set(issues))})
    if set(selectors)!=used_selectors:raise ValueError('Reviewed selector not matched exactly: '+str(set(selectors)-used_selectors))
    for (family,code),entries in indexes.items():files['dtc-guide-'+family+'-'+code+'.json']={'schemaVersion':SCHEMA,'family':family,'code':code,'sourceSha256':package_sha,'verified':False,'variants':entries}
    for family,entries in libraries.items():files['dtc-library-'+family+'.json']={'schemaVersion':SCHEMA,'family':family,'sourceSha256':package_sha,'variants':entries}
    files['dtc-library.json']={'schemaVersion':SCHEMA,'sourceSha256':package_sha,'modules':[{'family':family,'procedures':len(entries)} for family,entries in sorted(libraries.items())]}
    if any(len(encoded(data))>MAX_BYTES for data in files.values()):raise ValueError('Generated asset exceeds 128 KiB')
    report={'packageSha256':package_sha,'manuals':manual_counts,'procedures':len(seen),'steps':step_count,
      'families':{f:len(v) for f,v in sorted(libraries.items())},'codeIndexes':len(indexes),'reviewedSelectors':len(used_selectors),
      'routes':dict(route_counts),'files':len(files),'bytes':sum(len(encoded(v)) for v in files.values()),
      'largestBytes':max(len(encoded(v)) for v in files.values()),'review':review}
    return files,report

def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('package',type=Path);ap.add_argument('--output',required=True,type=Path);ap.add_argument('--reviewed',type=Path)
    ap.add_argument('--metric-rules',type=Path);ap.add_argument('--catalogs',type=Path)
    args=ap.parse_args();files,report=convert_package(args.package.read_bytes(),json.loads(args.reviewed.read_text()) if args.reviewed else None)
    args.output.mkdir(parents=True,exist_ok=True)
    for name,data in files.items():(args.output/name).write_bytes(encoded(data))
    # Rebuilding private staging must not retain superseded procedure hashes.
    for previous in args.output.glob('dtc-*.json'):
        if previous.name not in files and (re.fullmatch(r'dtc-[a-f0-9]{16}\.json',previous.name) or previous.name.startswith(('dtc-guide-','dtc-library'))):previous.unlink()
    (args.output/'package-review-report.json').write_bytes(encoded(report))
    from build_dtc_metrics import build_folder,DEFAULT_RULES
    metrics=build_folder(args.output,args.output/'metric-mappings',args.metric_rules or DEFAULT_RULES,args.catalogs)
    report['metricMappings']={k:v for k,v in metrics.items() if k not in ('codes','review')}
    (args.output/'package-review-report.json').write_bytes(encoded(report))
    print(json.dumps({k:v for k,v in report.items() if k!='review'},indent=2))

if __name__=='__main__':main()
