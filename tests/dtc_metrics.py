"""Synthetic metric extraction and source-bound associations, without private prose."""
import copy,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from build_dtc_metrics import build,digest,extract,sensor_inventory,validate_rules
from import_dtc_guides import encoded
import json
RULES=json.loads((Path(__file__).resolve().parents[1]/'data/dtc_metric_rules.json').read_text())
INV=sensor_inventory()
def proc(title='Rail pressure deviation',text='With the scan tool, read actual rail pressure.'):
 return {'schemaVersion':3,'family':'cr2','sourceId':'fixture-1','title':title,'possibleCauses':[],
 'source':{'file':'fixture.pdf','pages':[1]},'steps':[{'number':1,'text':text}]}
def refs(p):
 sha=digest(p);name='dtc-'+sha[:16]+'.json'
 return {name:p,'dtc-guide-cr2-P1187.json':{'schemaVersion':3,'family':'cr2','code':'P1187','variants':[{'sourceId':'fixture-1','file':name,'sha256':sha,'variant':p['title'],'issues':[],'selector':{'verified':True,'kind':'cr2-mask','values':[2]}}]}}
class Metrics(unittest.TestCase):
 def test_title_mapping_pair_and_source_step_references(self):
  plan=extract(proc(),RULES,INV);ids={m['id'] for m in plan['metrics']}
  self.assertTrue({'rail','railTarget','lowFuel','rpm'}<=ids)
  self.assertEqual(plan['status'],'associated');self.assertFalse(plan['reviewed'])
  self.assertTrue(any(e.get('step')==1 for m in plan['metrics'] for e in m['evidence']))
 def test_no_voltage_or_meter_fabrication(self):
  plan=extract(proc('Unknown circuit','Use a voltmeter to measure the battery voltage at the connector.'),RULES,INV)
  self.assertEqual(plan['metrics'],[]);self.assertTrue(plan['externalTests'])
  plan=extract(proc('Unknown circuit','Measure 5 volts at the sensor connector.'),RULES,INV)
  self.assertEqual(plan['metrics'],[])
 def test_explicit_scanner_reading_vs_incidental_or_cause(self):
  plan=extract(proc('Unknown condition','With the DRBIII, monitor coolant temperature.'),RULES,INV)
  self.assertIn('coolant',[m['id'] for m in plan['metrics']])
  p=proc('Unknown condition','Inspect the coolant temperature sensor wiring.');p['possibleCauses']=['Mass airflow sensor']
  plan=extract(p,RULES,INV);self.assertEqual(plan['metrics'],[]);self.assertGreaterEqual(len(plan['candidates']),2)
 def test_context_only_is_not_a_measured_glow_channel(self):
  plan=extract(proc('Glow plug failure','Inspect the connector.'),RULES,INV)
  self.assertEqual(plan['status'],'context-only');self.assertTrue(plan['unavailable'])
  self.assertEqual({m['id'] for m in plan['metrics']},{'battery','coolant','rpm'})
 def test_module_namespace_and_unknown_sensor_validation(self):
  p=proc('Rail pressure failure');p['family']='egs'
  self.assertEqual(extract(p,RULES,INV)['metrics'],[])
  p['family']='airbag';self.assertEqual(extract(p,RULES,INV)['status'],'unsupported-module')
  bad=copy.deepcopy(RULES);bad['rules'][0]['metrics']['cr2']=['notASensor']
  with self.assertRaises(ValueError):validate_rules(bad,INV)
 def test_source_hash_identity_selector_and_determinism(self):
  files=refs(proc());a,report=build(files,RULES,INV);b,_=build(dict(reversed(list(files.items()))),RULES,INV)
  self.assertEqual(encoded(a),encoded(b));entry=a['dtc-metrics-cr2-P1187.json']['variants'][0]
  self.assertEqual(entry['selector']['values'],[2]);self.assertIn('procedureSha256',entry)
  files['dtc-guide-cr2-P1187.json']['variants'][0]['sha256']='f'*64
  with self.assertRaises(ValueError):build(files,RULES,INV)
 def test_variant_heading_does_not_merge_distinct_conditions(self):
  p=proc('Rail pressure deviation','Inspect the connector.');files=refs(p)
  entry=copy.deepcopy(files['dtc-guide-cr2-P1187.json']['variants'][0]);entry['variant']='Boost pressure signal';entry['selector']['values']=[4]
  files['dtc-guide-cr2-P1187.json']['variants'].append(entry)
  assets,_=build(files,RULES,INV);first,second=assets['dtc-metrics-cr2-P1187.json']['variants']
  self.assertIn('rail',[m['id'] for m in first['metrics']]);self.assertNotIn('rail',[m['id'] for m in second['metrics']])
  self.assertIn('boost',[m['id'] for m in second['metrics']])
 def test_known_bad_boundary_blocked_but_catalog_independent(self):
  p=proc();files=refs(p);entry=files['dtc-guide-cr2-P1187.json']['variants'][0]
  entry['issues']=['Extraction boundary needs review']
  files['dtc-library-cr2.json']={'family':'cr2','variants':[entry]}
  assets,report=build(files,RULES,INV)
  self.assertEqual(assets['dtc-metrics-cr2-P1187.json']['variants'][0]['metrics'],[])
  self.assertEqual(report['review'][0]['status'],'review-required')
 def test_specific_title_outranks_secondary_step(self):
  p=proc('Low-side fuel pressure sensor','With the DRB, read actual rail pressure.')
  plan=extract(p,RULES,INV);roles={m['id']:m['role'] for m in plan['metrics']}
  self.assertEqual(roles['lowFuel'],'primary');self.assertEqual(roles['rail'],'supporting')
  self.assertEqual(plan['metrics'][0]['id'],'lowFuel')
 def test_invalid_subfault_selector_rejected(self):
  for selector in [{'verified':True,'kind':'cr2-mask','values':[3]},{'verified':True,'kind':'egs-symptom','values':[2]},{'verified':False,'kind':'cr2-mask','values':[2]}]:
   files=refs(proc());files['dtc-guide-cr2-P1187.json']['variants'][0]['selector']=selector
   with self.assertRaises(ValueError):build(files,RULES,INV)
 def test_bound_and_no_fuzzy_code_inference(self):
  p=proc(' '.join(a for r in RULES['rules'] for a in r['aliases']),'Inspect the connector.')
  plan=extract(p,RULES,INV);self.assertEqual(len(plan['metrics']),8);self.assertTrue(plan['omittedMetricIds'])
  files=refs(proc('Named condition P2600 in prose','Inspect connector.'));files.pop('dtc-guide-cr2-P1187.json')
  assets,_=build(files,RULES,INV);self.assertFalse(any('P2600' in name for name in assets))
if __name__=='__main__':unittest.main()
