import importlib.util
import math
from pathlib import Path


def audit():
    path = Path(__file__).parents[1]/'tools'/'audit_joint_motion.py'
    spec = importlib.util.spec_from_file_location('joint_audit',path)
    obj = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(obj)
    return obj


def capture(shake):
    yield '[JointStart] id=2 mod=body columns=time LeftHand'
    for i in range(1,301):
        a = math.radians(1 if shake and i%2 else 0)
        sign = -1 if i%2 else 1
        yield f'[JointFrame] 2 {i} {i/60},0,0,{sign*math.sin(a)},{sign*math.cos(a)},0,0,0'
    yield '[JointDone] id=2'


def test_alternating_quaternion_signs_and_repeated_reversals():
    mod = audit()
    for shake in (False,True):
        info = mod.summarize(*next(mod.traces(capture(shake))))['joints']['LeftHand']
        assert info['samples'] > 250
        assert (len(info['consecutive'])>250 if shake else info['reversals']==0)


def test_interrupted_and_restarted_captures():
    mod = audit()
    lines = list(capture(True))
    assert not list(mod.traces(lines[:201]+lines[202:]))
    sessions = list(mod.traces(lines[:201]+list(capture(False))))
    assert len(sessions)==1
    assert not mod.summarize(*sessions[0])['joints']['LeftHand']['reversals']
