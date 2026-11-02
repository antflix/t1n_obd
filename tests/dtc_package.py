#!/usr/bin/env python3
"""Package graph integrity, module separation and source-preservation regressions."""
import copy,hashlib,io,json,sys,unittest,zipfile,subprocess,tempfile
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from import_dtc_package import convert_package,MANUALS

def fixture():
    docs=[]
    for manual,category in zip(MANUALS,['BRAKES (CAB)','TRANSMISSION - NAG1','DRIVEABILITY - DIESEL','AIRBAG']):
        identity=manual+'-proc-001';filename=manual+'.pdf';sha='a'*64
        choices=[{'label':'Above 5.5 volts','next':{'type':'step','step_number':2,'step_id':identity+'-step-02','instructions':None},'source_text':'Go To 2'},
                 {'label':'Between 4.7 and 5.4 volts','next':{'type':'result','instructions':'Exact terminal instructions'},'source_text':'Exact terminal instructions'},
                 {'label':'Below 4.7 volts','next':{'type':'review','instructions':'Original unresolved instruction'},'source_text':'Original unresolved instruction'}]
        alias='P1330-STARTER RELAY CIRCUIT OPEN CIRCUIT' if manual=='powertrain' else 'Named condition'
        proc={'id':identity,'category':category,'title':alias,'aliases':[alias], 'possible_causes':[],
              'source_file':filename,'source_hash_sha256':sha,'source_pages':[1,2],'dtc_codes':['P1330'] if manual=='powertrain' else [],'entry_step_id':identity+'-step-01',
              'steps':[{'id':identity+'-step-01','number':1,'kind':'decision','instructions':'Question from original source',
               'source_text':'Question from original source\nGo To 2\nExact terminal instructions\nOriginal unresolved instruction\nNOTE: Retain trailing prerequisite.',
               'choices':choices,'status':'manual_review','review_reasons':['Source routing needs review'],'source_pages':[1],'warnings':[]},
               {'id':identity+'-step-02','number':2,'kind':'terminal_action','instructions':'Original terminal action','source_text':'Original terminal action','choices':[],'status':'ready','source_pages':[2]}]}
        docs.append({'schema_version':'1.0','manual':manual,'source_filename':filename,'source_sha256':sha,'pdf_pages':2,'procedures':[proc]})
    return docs

def archive(docs):
    out=io.BytesIO()
    with zipfile.ZipFile(out,'w') as z:
        for d in docs:z.writestr('sprinter_dtc/'+d['manual']+'.json',json.dumps(d))
    return out.getvalue()

class PackageTests(unittest.TestCase):
    def test_all_modules_routes_and_source_notes(self):
        files,report=convert_package(archive(fixture()))
        self.assertEqual((report['procedures'],report['steps']),(4,8))
        self.assertEqual(set(report['families']),{'abs','egs','cr2','airbag'})
        self.assertNotIn('dtc-guide-egs-P1330.json',files)
        self.assertIn('dtc-guide-cr2-P1330.json',files)
        self.assertEqual(files['dtc-library.json']['schemaVersion'],3)
        for proc in (d for d in files.values() if 'steps' in d):
            first,terminal=proc['steps']
            self.assertEqual([c['label'] for c in first['choices']],['Above 5.5 volts','Between 4.7 and 5.4 volts','Below 4.7 volts'])
            self.assertEqual(first['choices'][0]['target'],2)
            self.assertTrue(first['choices'][2]['unresolved'])
            self.assertIn('Retain trailing prerequisite',first['text'])
            self.assertEqual(first['sourcePages'],[1])
            self.assertEqual(terminal['choices'],[])
            self.assertEqual(proc['entryStep'],1)
    def test_reviewed_selector_is_exact_and_revision_bound(self):
        raw=archive(fixture());review={'packageSha256':hashlib.sha256(raw).hexdigest(),'selectors':{'cr2|powertrain-proc-001|P1330-STARTER RELAY CIRCUIT OPEN CIRCUIT':{'verified':True,'kind':'cr2-mask','values':[8]}}}
        files,_=convert_package(raw,review)
        self.assertEqual(files['dtc-guide-cr2-P1330.json']['variants'][0]['selector']['values'],[8])
        review['packageSha256']='b'*64
        with self.assertRaises(ValueError):convert_package(raw,review)
    def test_invalid_graph_code_provenance_and_pages_rejected(self):
        for mutate in [lambda p:p['steps'][0]['choices'][0]['next'].update(step_number=99),
                       lambda p:p['steps'][0]['choices'][0]['next'].update(type='command'),
                       lambda p:p.update(dtc_codes=['P9999']),
                       lambda p:p.update(source_file='other.pdf'),
                       lambda p:p['steps'][0].update(source_pages=[0]),
                       lambda p:p.update(category='UNKNOWN MODULE')]:
            docs=fixture();mutate(docs[0]['procedures'][0])
            with self.assertRaises(ValueError):convert_package(archive(docs))
    def test_blocked_code_does_not_hide_manual_reference(self):
        raw=archive(fixture());review={'packageSha256':hashlib.sha256(raw).hexdigest(),'blockedCodes':{'powertrain-proc-001':['P1330']}}
        files,_=convert_package(raw,review)
        self.assertNotIn('dtc-guide-cr2-P1330.json',files)
        self.assertEqual(len(files['dtc-library-cr2.json']['variants']),1)
    def test_bounded_assets(self):
        docs=fixture();docs[0]['procedures'][0]['steps'][1]['instructions']='x'*140000
        with self.assertRaises(ValueError):convert_package(archive(docs))


    def test_production_sd_filename_validator(self):
        root=Path(__file__).resolve().parents[1]
        source=(root/'firmware/t1n_obd/37_sd_storage.ino').read_text()
        validator=source[source.index('bool sdGuideName('):source.index('bool sdAllowedName(')]
        body='#include "FS.h"\n#include <cassert>\n'+validator+'''
int main(){
 for(const char *name:{"dtc-library.json","dtc-library-cr2.json","dtc-library-airbag.json","dtc-guide-cr2-P1330.json","dtc-catalog-hzr.json","dtc-0123456789abcdef.json"})assert(sdGuideName(name));
 for(const char *name:{"dtc-library-unknown.json","dtc-library-../cr2.json","../dtc-library.json","dtc-guide-wrong-P1330.json","dtc-library-cr2.json.part","dtc-0123456789abcdef.json.bak"})assert(!sdGuideName(name));
}
'''
        with tempfile.TemporaryDirectory() as directory:
            cpp=Path(directory)/'names.cpp';cpp.write_text(body);binary=Path(directory)/'names'
            subprocess.run(['g++','-std=c++17','-I'+str(root/'tests/fakes'),str(cpp),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)

if __name__=='__main__':unittest.main()
