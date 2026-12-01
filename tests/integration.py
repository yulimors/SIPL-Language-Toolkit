"""CLI, grammar, runtime, schema and visualization checks against independent expectations."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from jsonschema import Draft202012Validator

ROOT = Path(__file__).resolve().parents[1]
EXE = str(Path(sys.argv.pop(1)).resolve())
GRAMMAR = json.loads((ROOT / 'grammar/sipl.json').read_text(encoding='utf-8'))
SCHEMA = json.loads((ROOT / 'docs/cli.schema.json').read_text(encoding='utf-8'))
Draft202012Validator.check_schema(SCHEMA)
VALIDATOR = Draft202012Validator(SCHEMA)
SYNTAX = json.loads((ROOT / 'tests/syntax_cases.json').read_text(encoding='utf-8'))


def cli(cmd, source, *args, code=0, json_mode=True):
    with tempfile.TemporaryDirectory() as tmp:
        file = Path(tmp) / 'input.sipl'
        file.write_bytes(source.encode('utf-8'))
        proc = subprocess.run([EXE, cmd, str(file), *args, *(['--json'] if json_mode else [])],
                              capture_output=True, encoding='utf-8', timeout=15)
    if proc.returncode != code:
        raise AssertionError((proc.returncode, code, proc.stdout, proc.stderr))
    if not json_mode:
        return proc.stdout
    data = json.loads(proc.stdout)
    VALIDATOR.validate(data)
    return data


def verify_tree(node, source):
    span = node['span']
    assert 0 <= span['start'] < span['end'] <= len(source)
    if node['type'] == 'Token':
        assert source[span['start']:span['end']] == node['text']
        return [node['text']]
    category, rhs = GRAMMAR['rules'][node['rule']]
    assert node['category'] == category
    assert [c.get('category', c.get('kind')) for c in node['children']] == rhs
    return [leaf for c in node['children'] for leaf in verify_tree(c, source)]


class Tests(unittest.TestCase):
    def test_positive(self):
        for source in SYNTAX['positive']:
            with self.subTest(source=source):
                d = cli('parse', source)['result']
                self.assertEqual(''.join(verify_tree(d['parse_tree'], source)), ''.join(source.split()))
                self.assertEqual(d['ast']['type'], 'Program')

    def test_negative(self):
        for source in SYNTAX['negative']:
            with self.subTest(source=source):
                d = cli('check', source, code=2)
                self.assertIn(d['diagnostics'][0]['code'], ('SYNTAX', 'LEXICAL'))
                self.assertIsNotNone(d['diagnostics'][0]['span'])

    def test_positions(self):
        d = cli('check', 'begin\n  X := @\nend', code=2)
        self.assertEqual((d['diagnostics'][0]['span']['line'], d['diagnostics'][0]['span']['column']), (2, 8))
        source = 'begin if ¬M = N then M := M – N else skip end'
        verify_tree(cli('parse', source)['result']['parse_tree'], source)
        d = cli('parse', 'begin\n  X := (1 + 2) * 3\nend')['result']['ast']
        self.assertEqual(d['body']['span']['column'], 3)
        self.assertEqual(d['body']['value']['left']['span']['column'], 8)

    def test_runtime(self):
        cases = [
            ('begin R := 1; while Y > 0 do begin R := R * X; Y := Y - 1 end end', {'X':5,'Y':2}, {'X':5,'Y':0,'R':25}),
            ('begin while ¬M = N do if M > N then M := M - N else N := N - M end', {'M':48,'N':18}, {'M':6,'N':6}),
            ('begin if ¬(X = 0 ∨ Y > 1) then R := 1 else R := 0 end', {'X':2,'Y':1}, {'X':2,'Y':1,'R':1}),
            ('begin if 1 = 1 then skip else R := Z end', {}, {}),
            ('begin while 1 > 2 do R := Z end', {}, {}),
            ('begin if 1 > 2 then skip else R := -4 end', {}, {'R':-4}),
            ('begin X := 2; X := X – 1 end', {}, {'X':1}),
            ('begin X := 2; X := X − 1 end', {}, {'X':1}),
            ('begin X := 1; while X > 0 do X := X - 1; R := 7 end', {}, {'X':0,'R':7}),
            ('begin R := 2; if R > 1 then skip else skip; R := 5 end', {}, {'R':5}),
            ('begin R := 0008 * -002; T := 8--2 end', {}, {'R':-16,'T':10}),
            ('begin R := X * X + 1 end', {'X':10**100}, {'X':10**100,'R':10**200+1}),
            ('begin R := 1 - 4 - 5 end', {}, {'R':-8}),
            ('begin if 1 = 0 ∨ 2 > 1 then R := 4 else skip end', {}, {'R':4}),
        ]
        for source, state, expected in cases:
            with self.subTest(source=source):
                with tempfile.TemporaryDirectory() as tmp:
                    f=Path(tmp)/'state.json'; f.write_text(json.dumps(state), encoding='utf-8')
                    r=cli('run', source, '--state-file', str(f))['result']
                self.assertEqual(r['state'], expected)
                self.assertEqual(r['events'], [])

    def test_trace(self):
        r=cli('trace','begin X := 1; while X > 0 do X := X - 1 end')['result']
        events=r['events']
        self.assertEqual([e['id'] for e in events], list(range(1,len(events)+1)))
        self.assertEqual([e['value'] for e in events if e['kind']=='ConditionEvaluated'], [True,False])
        self.assertEqual([(e['old'],e['new']) for e in events if e['kind']=='VariableChanged'], [(None,1),(1,0)])
        self.assertEqual((events[0]['kind'],events[-1]['kind']), ('Started','Finished'))
        self.assertEqual((events[0]['state'],events[-1]['state']), ({},{'X':0}))
        self.assertEqual(r['state'],{'X':0})

    def test_errors(self):
        for source, code, status, diagnostic in [
            ('begin R := Z end',3,'undefined','UNDEFINED_VARIABLE'),
            ('begin if 1 = 1 ∨ Z = 0 then skip else skip end',3,'undefined','UNDEFINED_VARIABLE'),
            ('begin while 1 = 1 do skip end',4,'limit','STEP_LIMIT'),
            ('begin while 1 = 1 do begin skip; skip end end',4,'limit','STEP_LIMIT'),
        ]:
            with self.subTest(source=source):
                d=cli('trace',source,'--max-steps','8',code=code)
                self.assertEqual((d['status'],d['diagnostics'][0]['code']), (status,diagnostic))
                self.assertIsNone(d['result']['state'])
                self.assertEqual(d['result']['events'][-1]['kind'],'Finished')
                if code==4:self.assertEqual(d['result']['steps'],8)
        r=cli('trace','begin X := 2; while 1 = 1 do X := X * X end',code=4)
        self.assertEqual(r['diagnostics'][0]['code'],'INTEGER_LIMIT')
        self.assertEqual(cli('run','begin skip end','--state','{"X":'+str(1<<12000)+'}',code=4)['status'],'limit')
        self.assertEqual(cli('check','begin '+'begin '*130+'skip'+' end'*131,code=4)['diagnostics'][0]['code'],'STRUCTURE_LIMIT')

    def test_invalid_states(self):
        # Avoid Windows quoting ambiguities: test file interface as well as direct state.
        for text in ['[]','oops','{"X":true}','{"if":1}','{"1":1}','{"X":01}','{"X":1.2}','{"X":1e2}','{"X":"2"}','{"X":1,}','{"X":1,"X":2}','{"X":-}','{"X":2} trailing','{"\\uFFFF":1}','{"\\u00G0":1}','{"X":1','{"X','{"\\":2}']:
            with self.subTest(text=text), tempfile.TemporaryDirectory() as tmp:
                f=Path(tmp)/'state.json';f.write_text(text,encoding='utf-8')
                d=cli('run','begin skip end','--state-file',str(f),code=5)
                self.assertEqual(d['diagnostics'][0]['code'],'INVALID_STATE')
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/'state.json';f.write_text('{"\\u0058":-2,"Y":0}',encoding='utf-8')
            self.assertEqual(cli('run','begin skip end','--state-file',str(f))['result']['state'],{'X':-2,'Y':0})
        for limit in ['0','-1','abc','3.5']:
            self.assertEqual(cli('run','begin skip end','--max-steps',limit,code=5)['diagnostics'][0]['code'],'INVALID_LIMIT')

    def test_visualization(self):
        source='begin if ¬(X > 2) then R := (X + 1) * 2 else skip end'
        data=cli('parse',source)['result']
        for tree in ('parse','ast'):
            for fmt in ('json','text','dot','svg'):
                with self.subTest(tree=tree,fmt=fmt):
                    out=cli('visualize',source,'--tree',tree,'--format',fmt)['result']['content']
                    if fmt=='json':self.assertEqual(out,data['parse_tree' if tree=='parse' else 'ast'])
                    if fmt=='text':self.assertIn('@1:1',out)
                    if fmt=='dot':self.assertIn('digraph SIPL',out);self.assertIn('->',out)
                    if fmt=='svg':
                        root=ET.fromstring(out)
                        for g in root.findall('.//{http://www.w3.org/2000/svg}g'):
                            a,b=int(g.attrib['data-start']),int(g.attrib['data-end'])
                            self.assertIn(source[a:b],g.find('{http://www.w3.org/2000/svg}title').text)
        out=cli('visualize',source,'--tree','compare','--format','html')['result']['content']
        self.assertEqual(out.count('<svg '),2)
        self.assertIn('addEventListener',out)
        self.assertIn('Parse Tree',out)
        self.assertIn('AST',out)
        cli('visualize',source,'--tree','compare','--format','dot',code=5)
        cli('visualize',source,'--tree','other',code=5)
        cli('visualize',source,'--format','bad',code=5)
        with tempfile.TemporaryDirectory() as tmp:
            f=Path(tmp)/'comparison.html';d=cli('visualize',source,'--tree','compare','--format','html','-o',str(f))
            self.assertEqual(f.read_text(encoding='utf-8'),out)
            self.assertEqual(d['result']['path'],str(f))
        self.assertIn('Program',cli('parse',source,json_mode=False))
        self.assertIn('Syntax OK',cli('check',source,json_mode=False))
        self.assertIn('Started',cli('trace','begin skip end',json_mode=False))
        self.assertEqual(json.loads(cli('run','begin X := 1 end',json_mode=False)),{'X':1})

    def test_cli_usage(self):
        self.assertEqual(subprocess.run([EXE,'--version'],capture_output=True,text=True).stdout.strip(),'1.0.0')
        self.assertIn('visualize',subprocess.run([EXE,'--help'],capture_output=True,text=True).stdout)
        for args in (['run','--json'],['bad','--json'],['check','missing.sipl','--json']):
            p=subprocess.run([EXE,*args],capture_output=True,encoding='utf-8')
            self.assertEqual(p.returncode,5);VALIDATOR.validate(json.loads(p.stdout))
        p=subprocess.run([EXE,'run','-','--json'],input='begin R := 4 end',capture_output=True,encoding='utf-8')
        self.assertEqual(json.loads(p.stdout)['result']['state'],{'R':4})
        cli('check','begin skip end','--bad','a',code=5)
        cli('run','begin skip end','--state',code=5)
        cli('check','begin skip end','--max-steps','3',code=5)

if __name__=='__main__':
    unittest.main(verbosity=2)
