"""Host collector fixtures: read-only default, exact confirmation, no POST retries."""
import importlib.util
from pathlib import Path
import unittest

spec=importlib.util.spec_from_file_location('collector',Path(__file__).resolve().parents[1]/'scripts/collect_abs_off_qualification.py')
collector=importlib.util.module_from_spec(spec);spec.loader.exec_module(collector)


class CollectorTests(unittest.TestCase):
    def status(self,state='idle'):
        return {'firmware':collector.PROFILE,'hasOnCommand':False,'state':state,
                'ownsUart':state in ('collecting','stop unconfirmed')}

    def test_default_is_one_read_only_request(self):
        calls=[]
        def request(*args):calls.append(args);return self.status()
        result=collector.collect('http://fixture',request=request)
        self.assertEqual(calls,[('http://fixture/api/abs/off-qualification',)])
        self.assertFalse(result['postAttempted'])

    def test_missing_confirmation_never_posts(self):
        calls=[]
        def request(*args):calls.append(args);return self.status()
        with self.assertRaisesRegex(ValueError,'confirmation'):
            collector.collect('http://fixture',run=True,request=request)
        self.assertEqual(len(calls),1)

    def test_ambiguous_post_is_observed_without_resending(self):
        calls=[];reads=0;ticks=[0]
        def request(url,method='GET',body=None):
            nonlocal reads
            calls.append((method,body))
            if method=='POST':raise TimeoutError('Reply lost after request was sent')
            reads+=1
            return self.status('captured' if reads>=3 else 'collecting' if reads==2 else 'idle')
        result=collector.collect('http://fixture',True,True,request,lambda:ticks[0],lambda n:ticks.__setitem__(0,ticks[0]+n))
        self.assertEqual([c for c in calls if c[0]=='POST'],[('POST',b'confirm=parked-key-on-engine-off')])
        self.assertTrue(result['postReplyUnconfirmed'])
        self.assertEqual(result['scanner']['state'],'captured')

    def test_unconfirmed_stop_is_never_released_by_collection(self):
        calls=[]
        def request(*args):calls.append(args);return self.status('stop unconfirmed')
        result=collector.collect('http://fixture',request=request)
        self.assertEqual(result['scanner']['state'],'stop unconfirmed')
        with self.assertRaisesRegex(ValueError,'owns diagnostics'):
            collector.collect('http://fixture',True,True,request)
        self.assertTrue(all(len(args)==1 for args in calls))

    def test_pulse_uses_separate_endpoint_and_explicit_token_once(self):
        calls=[];reads=0;ticks=[0]
        def request(url,method='GET',body=None):
            nonlocal reads
            calls.append((url,method,body))
            if method=='POST':return {'queued':True,'hasOnCommand':True}
            reads+=1
            return {'firmware':collector.PULSE_PROFILE,'hasOnCommand':True,'ownsUart':False,
                    'state':'captured' if reads>1 else 'idle'}
        evidence=collector.collect('http://fixture',True,True,request,lambda:ticks[0],lambda n:ticks.__setitem__(0,ticks[0]+n),pulse=True,pulse_confirmed=True)
        self.assertEqual(evidence['scanner']['state'],'captured')
        self.assertEqual([c for c in calls if c[1]=='POST'],[('http://fixture/api/abs/pulse-qualification','POST',b'confirm=parked-key-on-engine-off-one-pump-pulse')])

    def test_pulse_requires_separate_explicit_authorization(self):
        data={'firmware':collector.PULSE_PROFILE,'hasOnCommand':True,'state':'idle','ownsUart':False}
        calls=[]
        def request(*args):calls.append(args);return data
        with self.assertRaisesRegex(ValueError,'Separate explicit'):
            collector.collect('http://fixture',True,True,request,pulse=True)
        self.assertEqual(len(calls),1)
        with self.assertRaises(ValueError):
            collector.collect('http://fixture',True,True,request)
        self.assertEqual(len(calls),2)

    def test_wrong_firmware_or_changed_contract_refuses_to_run(self):
        for data in ({'firmware':'1.10.47-history-export-test','hasOnCommand':False,'state':'idle'},
                     {'firmware':collector.PROFILE,'hasOnCommand':True,'state':'idle'}):
            calls=[]
            def request(*args):calls.append(args);return data
            with self.assertRaises(ValueError):collector.collect('http://fixture',True,True,request)
            self.assertEqual(len(calls),1)


if __name__=='__main__':unittest.main()
