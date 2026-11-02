"""Reference importer checks with synthetic facts, never private manual prose."""
import importlib.util
from pathlib import Path
import unittest
spec=importlib.util.spec_from_file_location('catalog',Path(__file__).resolve().parents[1]/'scripts/import_fault_catalog.py')
imp=importlib.util.module_from_spec(spec);spec.loader.exec_module(imp)
def row(family='cr2',code='P1000',sub=1):
    return dict(family=family,code=code,subFault=sub,label='Fixture component',meaning='Fixture condition',pdfPage=33,rowTop=10,rowBottom=20,columns='001')
class Catalog(unittest.TestCase):
    def test_code_namespaces(self):
        self.assertEqual(imp.normalize_code('0100','cr2'),'P0100')
        self.assertEqual(imp.normalize_code('81001','hzr'),'B1001')
        self.assertEqual(imp.normalize_code('51DF','esp'),'51DF')
        self.assertIsNone(imp.normalize_code('Code','esp'))
        self.assertIsNone(imp.normalize_code('001','cr2'))
        self.assertEqual(imp.normalize_code('1','airbag'),'1')
    def test_conflicting_ocr_requires_review(self):
        a=row();b={**a,'code':'P1008'}
        with self.assertRaises(ValueError):imp.catalogs([a,b],{},'a'*64)
        files,_=imp.catalogs([a,b],{'rows':{'cr2|33|10':['P1000']}},'a'*64)
        self.assertEqual(files['dtc-catalog-cr2.json']['records'],[{k:a[k] for k in ['code','subFault','label','meaning','pdfPage']}])
    def test_module_identity_and_symptom_are_preserved(self):
        a=row('cr2','P2600');b=row('egs','P2600',None)
        files,_=imp.catalogs([a,b],{'egsSymptoms':{'P2600':21}},'a'*64)
        self.assertEqual(files['dtc-catalog-cr2.json']['records'][0]['subFault'],1)
        self.assertEqual(files['dtc-catalog-egs.json']['records'][0]['subFault'],21)
    def test_drb_alias_is_separate(self):
        a=row('hzr','B1001',5);a['columns']='005 9001 05'
        files,_=imp.catalogs([a],{},'a'*64)
        alias=files['dtc-catalog-hzr.json']['records'][0]['aliases'][0]
        self.assertEqual(alias,{'system':'Dodge DRBIII','code':'9001','subFault':'05'})
    def test_unresolved_source_issue_is_not_published(self):
        with self.assertRaises(ValueError):imp.catalogs([row()],{},'a'*64,[{'family':'cr2','page':33,'raw':'damaged'}])
if __name__=='__main__':unittest.main()
