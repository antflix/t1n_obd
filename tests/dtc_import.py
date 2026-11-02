"""Importer regression fixtures; no private manual content or vehicle access."""
import copy
import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('importer', Path(__file__).resolve().parents[1]/'scripts/import_dtc_guides.py')
imp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(imp)


def fixture():
    return {'dtc':'P0100','variant':'P0100-LOW SIGNAL','procedure_id':'PROC_001',
            'possible_causes':['Source cause'], 'step_count':2,
            'steps':[{'step':1,'text':'Inspect wiring.\nYes → Go To 2\nNo → Test Complete.',
                      'yes':'Go To 2','no':'Test Complete.'},
                     {'step':2,'text':'Check connector.','yes':'Repair per source.','no':'Test Complete.'}]}


class Import(unittest.TestCase):
    def test_source_preserved_and_branches_structured(self):
        row=fixture();files,report=imp.convert([row],'a'*64)
        index=files['dtc-guide-cr2-P0100.json'];proc=files[index['variants'][0]['file']]
        self.assertEqual(proc['steps'][0]['text'],'Inspect wiring.')
        self.assertEqual(proc['steps'][0]['sourceText'],row['steps'][0]['text'])
        self.assertEqual(proc['steps'][0]['choices'][0]['target'],2)
        self.assertFalse(proc['verified'])
        self.assertEqual(report['verifiedProcedures'],0)

    def test_variants_deduplicate_content_without_assuming_aliases(self):
        row=fixture();second=copy.deepcopy(row);second['variant']='P0100-HIGH SIGNAL'
        files,report=imp.convert([row,second],'a'*64)
        self.assertEqual(report['variants'],2);self.assertEqual(report['procedureFiles'],1)
        self.assertEqual(len(files['dtc-guide-cr2-P0100.json']['variants']),2)
        second['dtc']='P2011';second['variant']='P2011-OTHER CODE'
        files,report=imp.convert([row,second],'a'*64)
        self.assertEqual(report['entriesNeedingReview'],2)

    def test_missing_destination_never_guessed(self):
        row=fixture();row['steps'][0]['yes']='Go To 99'
        files,report=imp.convert([row],'a'*64)
        branch=next(v for v in files.values() if 'steps' in v)['steps'][0]['choices'][0]
        self.assertTrue(branch['unresolved']);self.assertNotIn('target',branch)
        self.assertIn('missing step 99',str(report))

    def test_extraction_tail_is_flagged_but_original_retained(self):
        row=fixture();row['steps'][0]['yes']='Go To 2 P0100-LOW SIGNAL — Continued'
        files,report=imp.convert([row],'a'*64)
        self.assertIn('page-header',str(report))
        self.assertIn('Continued',next(v for v in files.values() if 'steps' in v)['steps'][0]['choices'][0]['text'])

    def test_bad_identity_and_duplicate_step_numbers_rejected(self):
        for change in ['identity','steps']:
            row=fixture()
            if change=='identity':row['dtc']='../logs'
            else:row['steps'][1]['step']=1
            with self.assertRaises(ValueError):imp.convert([row],'a'*64)

    def test_duplicate_entry_reported(self):
        row=fixture();_,report=imp.convert([row,copy.deepcopy(row)],'a'*64)
        self.assertEqual(report['variants'],1);self.assertIn('Duplicate',str(report))

    def test_explicit_subfault_selector_and_module_namespace(self):
        row=fixture();row['selector']={'verified':True,'kind':'cr2-mask','values':[1]}
        files,_=imp.convert([row],'a'*64,'cr2')
        self.assertEqual(files['dtc-guide-cr2-P0100.json']['variants'][0]['selector'],row['selector'])
        with self.assertRaises(ValueError):imp.convert([row],'a'*64,'egs')
        row['selector']['values']=[3]
        with self.assertRaises(ValueError):imp.convert([row],'a'*64)
        row['selector']={'verified':False,'kind':'cr2-mask','values':[1]}
        with self.assertRaises(ValueError):imp.convert([row],'a'*64)
        row.pop('selector');files,_=imp.convert([row],'a'*64,'egs')
        self.assertIn('dtc-guide-egs-P0100.json',files)
        self.assertIsNone(files['dtc-guide-egs-P0100.json']['variants'][0]['selector'])


if __name__=='__main__':unittest.main()
