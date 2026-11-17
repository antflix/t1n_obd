#!/usr/bin/env python3
"""Collect fixed ABS research evidence; GET-only unless --run is explicit.

OFF-only by default. --pulse requires a distinct firmware profile and separate
pump-ON/OFF authorization; it cannot activate ON in the OFF-only firmware.

Running changes diagnostic ownership and writes the factory routine/OFF command.
Requires confirmed parked conditions, ignition ON, engine stopped and OBD wired.
It never sends raw ECU payloads or retries an ambiguous POST.
"""
import argparse
from datetime import datetime, timezone
import json
from pathlib import Path
import time
from urllib.request import Request, urlopen

PROFILE='1.10.47-abs-off-qualification-r2'
ENDPOINT='/api/abs/off-qualification'
PULSE_PROFILE='1.10.47-abs-pulse-qualification'
PULSE_ENDPOINT='/api/abs/pulse-qualification'


def http_json(url, method='GET', body=None):
    headers={'Cache-Control':'no-cache'}
    if body is not None:
        headers['Content-Type']='application/x-www-form-urlencoded'
    request=Request(url,data=body,headers=headers,method=method)
    with urlopen(request,timeout=5) as response:
        data=response.read(16385)
    if len(data)>16384:
        raise ValueError('Qualification response exceeds the bounded contract')
    return json.loads(data)


def validate(data, pulse=False):
    if not isinstance(data,dict) or data.get('firmware')!=(PULSE_PROFILE if pulse else PROFILE) or data.get('hasOnCommand') is not pulse:
        raise ValueError('Requested qualification profile is not installed or its contract differs')
    if data.get('state') not in ('idle','collecting','captured','failed','stop unconfirmed'):
        raise ValueError('Unknown qualification state')
    return data


def collect(base, run=False, confirmed=False, request=http_json, clock=time.monotonic, sleep=time.sleep, *, pulse=False, pulse_confirmed=False):
    url=base.rstrip('/')+(PULSE_ENDPOINT if pulse else ENDPOINT)
    current=validate(request(url),pulse)
    evidence={'hostUtc':datetime.now(timezone.utc).isoformat(), 'postAttempted':False,
              'postReplyUnconfirmed':False,'errors':[], 'scanner':current}
    if run:
        if not confirmed:
            raise ValueError('Explicit parked/key-on/engine-off/OBD confirmation required')
        if pulse and not pulse_confirmed:
            raise ValueError('Separate explicit authorization for one pump-ON/OFF pulse required')
        if current.get('ownsUart') or current['state']=='stop unconfirmed':
            raise ValueError('Existing qualification owns diagnostics; do not restart or release it automatically')
        evidence['postAttempted']=True
        try:
            confirmation=b'confirm=parked-key-on-engine-off-one-pump-pulse' if pulse else b'confirm=parked-key-on-engine-off'
            result=request(url,'POST',confirmation)
            if result.get('queued') is not True or result.get('hasOnCommand') is not pulse:
                raise ValueError('Start acknowledgment differs from the OFF-only contract')
        except Exception as exc:
            # The request may already have been processed. Observe; never resend.
            evidence['postReplyUnconfirmed']=True
            evidence['errors'].append(str(exc))
        deadline=clock()+40
        while clock()<deadline:
            sleep(2)
            try:
                current=validate(request(url),pulse)
                evidence['scanner']=current
            except Exception as exc:
                evidence['errors'].append(str(exc))
                continue
            if current['state']!='collecting':
                if current['state']=='idle':
                    evidence['errors'].append('No qualification run was confirmed; no retry sent')
                break
        else:
            evidence['errors'].append('Observation timed out; no restart/cancel/release was sent')
    return evidence


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url',default='http://192.168.8.111')
    parser.add_argument('--output',type=Path,required=True)
    parser.add_argument('--run',action='store_true')
    parser.add_argument('--pulse',action='store_true',help='Select the separate pump-ON/OFF research profile; GET-only unless --run')
    parser.add_argument('--confirm-one-two-second-pump-pulse',action='store_true')
    parser.add_argument('--confirm-parked-key-on-engine-off-obd-connected',action='store_true')
    args=parser.parse_args()
    if args.output.exists():
        raise SystemExit('Output already exists; choose a new evidence filename')
    evidence=collect(args.url,args.run,args.confirm_parked_key_on_engine_off_obd_connected,
                     pulse=args.pulse,pulse_confirmed=args.confirm_one_two_second_pump_pulse)
    args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(evidence,indent=2)+'\n')
    print('Saved:',args.output)
    print('Scanner state:',evidence['scanner']['state'])
    if evidence['errors']:
        print('Collection warnings:',len(evidence['errors']))
    if evidence['scanner']['state']=='stop unconfirmed':
        print('Stop unconfirmed: physical stopped confirmation is required; UART ownership was not released.')


if __name__=='__main__':
    main()
