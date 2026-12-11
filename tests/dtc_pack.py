#!/usr/bin/env python3
"""Fault-reference pack: generator, firmware reader (dtc_pack.h) and resolver (fault_reference.h).

Uses a small synthetic reference, never the private manuals.
"""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import build_dtc_pack  # noqa: E402


def procedure(family, title, steps):
    conditions = title + '\n\nWhen Monitored:  With the ignition\non.\n\nSet Condition:   Battery voltage is below 6.0 volts.'
    return {'schemaVersion': 3, 'family': family, 'title': title, 'aliases': [title], 'conditions': conditions,
            'entryStep': 1, 'possibleCauses': ['WIRING', 'STARTER RELAY', 'WIRING'], 'source': {'file': 'manual.pdf', 'pages': [4, 5]},
            'sourceId': family + '-proc-1', 'verified': False, 'steps': steps}


def step(number, text, choices, kind='decision', status='ready'):
    return {'number': number, 'kind': kind, 'status': status, 'text': text, 'sourceText': text + ' (source)',
            'reviewReasons': ['Needs review'] if status == 'manual_review' else [], 'sourcePages': [4], 'warnings': [],
            'choices': choices}


def write_fixture(folder):
    def save(name, data):
        (folder / name).write_text(json.dumps(data))

    def save_proc(data):
        body = json.dumps(data).encode()
        name = 'dtc-' + hashlib.sha256(body).hexdigest()[:16] + '.json'
        (folder / name).write_bytes(body)
        return name

    starter = save_proc(procedure('cr2', 'P1330-STARTER RELAY OPEN', [
        # Text as the manuals extract it: page wraps, a split word, a warning in capitals.
        step(1, 'Turn the ignition off.\nNOTE: Check connectors - Clean/repair as\nnecessary.\n'
                'WARNING: DO NOT STAND IN A DIRECT LINE WITH THE FAN. DO NOT PUT YOUR HANDS\nNEAR THE PULLEYS.\n'
                'Measure the resistance of the Starter Relay circuit between the ECM harness\nconnector and the relay. → check 5°C\n'
                'Is the resistance below 5.0 ohms?',
             [{'label': 'Yes', 'text': 'Go To  2', 'target': 2},
              {'label': 'No', 'text': 'Replace the Starter Relay in accordance with the Service Infor-\nmation.\n'
                                      'Perform ROAD TEST VERIFICATION - VER-2.'}]),
        step(2, 'Replace the relay.', [{'label': 'Unknown', 'text': 'Review', 'unresolved': True}], status='manual_review'),
    ]))
    short = save_proc(procedure('cr2', 'P1330-STARTER RELAY SHORT', [step(1, 'Repair the short.', [], kind='terminal_action')]))
    trans = save_proc(procedure('egs', 'SOLENOID CIRCUIT', [step(1, 'Check the solenoid.', [], kind='terminal_action')]))
    save('dtc-catalog-cr2.json', {'schemaVersion': 1, 'family': 'cr2', 'source': {'title': 'Guide'}, 'records': [
        {'code': 'P1330', 'subFault': 8, 'label': 'Starter relay', 'meaning': 'Open circuit', 'pdfPage': 3},
        {'code': 'P1330', 'subFault': 4, 'label': 'Starter relay', 'meaning': 'Short circuit', 'pdfPage': 3},
        {'code': 'P1330', 'subFault': 12, 'label': 'Starter relay output', 'meaning': 'Both', 'pdfPage': 3},
        {'code': 'P0100', 'subFault': 1, 'label': 'MAF sensor', 'meaning': 'Low', 'definitionMeaning': 'Signal low',
         'notes': ['The guide says otherwise; definition differs.'], 'pdfPage': 1},
    ]})
    save('dtc-catalog-egs.json', {'schemaVersion': 1, 'family': 'egs', 'records': [
        {'code': 'P2315', 'subFault': 35, 'label': 'CAN event', 'meaning': 'Signal offline', 'pdfPage': 79}]})
    save('dtc-catalog-esp.json', {'schemaVersion': 1, 'family': 'esp', 'records': [
        {'code': '5100', 'subFault': None, 'label': 'Control unit', 'meaning': '', 'pdfPage': 1}]})
    variant = {'aliases': [], 'issues': [], 'stepCount': 2, 'verified': False, 'sourceId': 'cr2-proc-1'}
    save('dtc-guide-cr2-P1330.json', {'schemaVersion': 3, 'family': 'cr2', 'code': 'P1330', 'variants': [
        dict(variant, file=starter, variant='P1330-STARTER RELAY OPEN', selector={'kind': 'cr2-mask', 'values': [8], 'verified': True}),
        dict(variant, file=short, variant='P1330-STARTER RELAY SHORT', selector={'kind': 'cr2-mask', 'values': [4], 'verified': True}),
    ]})
    save('dtc-guide-cr2-P0100.json', {'schemaVersion': 3, 'family': 'cr2', 'code': 'P0100', 'variants': [
        dict(variant, file=short, variant='MAF', selector={'kind': 'cr2-mask', 'values': [1], 'verified': True})]})
    save('dtc-library-egs.json', {'schemaVersion': 3, 'family': 'egs', 'variants': [
        dict(variant, file=trans, variant='SOLENOID CIRCUIT', aliases=['SOLENOID CIRCUIT', 'SOLENOID SHORT'], selector=None)]})


TEST = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>
#include "fault_reference.h"
using namespace dtc_pack;
static std::vector<uint8_t> load(const char *p){FILE *f=fopen(p,"rb");std::vector<uint8_t> b;int c;while((c=fgetc(f))!=EOF)b.push_back(uint8_t(c));fclose(f);return b;}
static DtcSubFault sub(uint8_t kind,uint8_t value){DtcSubFault s;s.kind=kind;s.value=value;s.state=DTC_DETAIL_OK;return s;}
int main(int,char **argv){
  std::vector<uint8_t> b=load(argv[1]);
  const char *why=nullptr;
  Pack p=open(b.data(),b.size(),&why);
  assert(p.ready()&&!*why);
  assert(p.familyCount()==16&&p.procedureCount()==3);
  char desc[256],detail[512];
  // Known mask 8: open circuit; only the matching verified procedure.
  fault_ref::Resolved r=fault_ref::resolve(p,0,"P1330",sub(DTC_CR2_MASK,8),desc,sizeof desc,detail,sizeof detail);
  assert(!strcmp(desc,"Starter relay / Starter relay output"));
  assert(r.subValid&&r.matched&&r.subMatches==1&&strstr(detail,"Open circuit")&&!strstr(detail,"Short"));
  assert(r.guideCount==1);
  const Family &cr2=p.family(uint32_t(r.family));
  assert(!strcmp(p.str(p.guides(cr2)[r.guides[0]].variant),"P1330 \xE2\x80\xA2 Starter Relay Open"));
  // Mask 12 matches all three records (each record's bits are set) and both procedures.
  r=fault_ref::resolve(p,0,"P1330",sub(DTC_CR2_MASK,12),desc,sizeof desc,detail,sizeof detail);
  assert(r.subMatches==3&&r.guideCount==2&&strstr(detail,"Both"));
  // Unknown sub-fault: description only, every procedure, not matched.
  DtcSubFault failed;failed.state=DTC_DETAIL_FAILED;
  r=fault_ref::resolve(p,0,"P1330",failed,desc,sizeof desc,detail,sizeof detail);
  assert(!r.subValid&&!r.matched&&r.guideCount==2&&!detail[0]);
  // A mask with no matching record says so and offers nothing.
  r=fault_ref::resolve(p,0,"P1330",sub(DTC_CR2_MASK,2),desc,sizeof desc,detail,sizeof detail);
  assert(r.subMatches==0&&r.guideCount==0&&strstr(detail,"No verified description"));
  // A disputed definition blocks procedures.
  r=fault_ref::resolve(p,0,"P0100",sub(DTC_CR2_MASK,1),desc,sizeof desc,detail,sizeof detail);
  assert(r.conflict&&r.guideCount==0&&strstr(detail,"Signal low")&&strstr(detail,"Note: "));
  // EGS symptoms match by value; the wrong module kind is ignored.
  r=fault_ref::resolve(p,2,"P2315",sub(DTC_EGS_SYMPTOM,35),desc,sizeof desc,detail,sizeof detail);
  assert(r.subValid&&r.subMatches==1&&strstr(detail,"Signal offline"));
  r=fault_ref::resolve(p,2,"P2315",sub(DTC_CR2_MASK,35),desc,sizeof desc,detail,sizeof detail);
  assert(!r.subValid);
  r=fault_ref::resolve(p,0,"P9999",failed,desc,sizeof desc,detail,sizeof detail);
  assert(!strcmp(desc,"Code not in this module's reference"));
  // Non-standard codes, the library and a walk through the steps.
  int esp=p.familyIndex("esp");uint16_t n=0;assert(esp>=0&&findRecords(p,p.family(uint32_t(esp)),"5100",n)&&n==1);
  const Family &egs=p.family(uint32_t(p.familyIndex("egs")));
  assert(egs.libraryCount==1&&!strcmp(p.str(p.library(egs)[0].aliases),"Solenoid Short"));
  r=fault_ref::resolve(p,0,"P1330",sub(DTC_CR2_MASK,8),desc,sizeof desc,detail,sizeof detail);
  const Procedure &pr=p.procedure(p.guides(cr2)[r.guides[0]].procedure);
  const Step *s1=p.step(pr,pr.entryStep);assert(s1&&s1->choiceCount==2);
  // Laid-out text (v2): sentences rejoined, the warning re-cased, emphasis marked.
  assert(!strcmp(p.str(s1->text),
    "ATurn the ignition off.\n"
    "NCheck connectors - Clean/repair as necessary.\n"
    "WDo not stand in a direct line with the fan. Do not put your hands near the pulleys.\n"
    "AMeasure the resistance of the Starter Relay circuit between the ECM harness connector and the relay. -> check \x02" "5\xC2\xB0" "C\x03\n"
    "QIs the resistance below 5.0 ohms?"));
  assert(!strcmp(p.str(p.choices(*s1)[1].text),
    "AReplace the Starter Relay in accordance with the Service Information.\nVPerform \x02ROAD TEST VERIFICATION - VER-2\x03."));
  assert(!strcmp(p.str(pr.conditions),"LWhen monitored\x1fWith the ignition on.\nLSet condition\x1f" "Battery voltage is below \x02" "6.0 volts\x03."));
  assert(!strcmp(p.str(pr.causes),"BWiring\nBStarter relay"));
  assert(!strcmp(p.str(pr.title),"P1330 \xE2\x80\xA2 Starter Relay Open")&&s1->sourceText==0);
  assert(p.choices(*s1)[0].target==2&&p.choices(*s1)[1].target==0);
  const Step *s2=p.step(pr,2);assert(s2&&s2->status==1&&p.choices(*s2)[0].unresolved);
  // Labels.
  char text[64];fault_ref::codeText(0x1330,text);assert(!strcmp(text,"P1330"));
  fault_ref::codeText(0xD100,text);assert(!strcmp(text,"U1100"));
  fault_ref::subFaultLabel(0,sub(DTC_CR2_MASK,8),text,sizeof text);assert(!strcmp(text,"Failure mask 8 (0x08)"));
  fault_ref::statusLabel(0,0x60,text,sizeof text);assert(!strcmp(text,"Active"));
  // Any corrupted byte, truncation or bad route is rejected.
  for(size_t i=0;i<b.size();i+=97){std::vector<uint8_t> c=b;c[i]^=0x5A;assert(!open(c.data(),c.size()).ready());}
  assert(!open(b.data(),b.size()-1).ready());
  assert(!open(nullptr,0).ready());
  puts("dtc pack ok");
}
'''


def main():
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        source = tmp / 'reference'
        source.mkdir()
        write_fixture(source)
        pack, stats = build_dtc_pack.build(source)
        assert stats['procedures'] == 3 and stats['records'] == 6, stats
        (tmp / 'pack.bin').write_bytes(pack)
        (tmp / 'test.cpp').write_text(TEST)
        subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-I' + str(ROOT / 'firmware/t1n_obd'), str(tmp / 'test.cpp'),
                        '-o', str(tmp / 'test')], check=True)
        subprocess.run([str(tmp / 'test'), str(tmp / 'pack.bin')], check=True)
        # A route to a missing step is refused by the generator.
        bad = tmp / 'bad'
        bad.mkdir()
        write_fixture(bad)
        for path in bad.glob('dtc-*.json'):
            if len(path.name) == 25:
                data = json.loads(path.read_text())
                if data['steps'][0]['choices']:
                    data['steps'][0]['choices'][0]['target'] = 9
                    body = json.dumps(data).encode()
                    path.unlink()
                    name = 'dtc-' + hashlib.sha256(body).hexdigest()[:16] + '.json'
                    (bad / name).write_bytes(body)
                    for guide in bad.glob('dtc-guide-*.json'):
                        guide.write_text(guide.read_text().replace(path.name, name))
        try:
            build_dtc_pack.build(bad)
        except SystemExit as exc:
            assert 'missing step' in str(exc), exc
        else:
            raise AssertionError('bad route accepted')
    print('dtc pack generator ok')


if __name__ == '__main__':
    main()
