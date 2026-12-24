import sys,re
s=open(sys.argv[1]).read()
def cut(s, start):
    i=start; d=0
    while True:
        if s[i]=='(': d+=1
        elif s[i]==')':
            d-=1
            if d==0: return s[:start]+s[i+1:]
        i+=1
for n in ['GND','+5V']:
    i=s.find('(net %s\n'%n)
    if i<0: i=s.find('(net %s '%n)
    s=cut(s,i)
    s=re.sub(r'(\(class kicad_default [^\n]*?) %s( )'%re.escape(n), r'\1\2', s, count=1)
    s=re.sub(r' %s( |\n)'%re.escape(n), r'\1', s[:s.find('(class')]+'',0) if False else s
s=s.replace('(circuit\n        (use_via', '(circuit\n        (use_layer F.Cu)\n        (use_via',1) if 'toponly' in sys.argv else s
import os
anyn=os.environ.get('ANY','').split()
if anyn:
    i=s.find('(class kicad_default'); j=s.find('(circuit', i)
    head=s[i:j]
    for n in anyn: head=re.sub(r'(\s)%s(?=\s)'%re.escape(n), r'\1', head)
    s=s[:i]+head+s[j:]
    # chiude la classe kicad_default e ne aggiunge una senza vincolo di strato
    k=s.find('(wiring')
    cls='    (class anylayer %s\n      (circuit\n        (use_via Via[0-1]_600:300_um)\n      )\n      (rule\n        (width 300)\n        (clearance 200.1)\n      )\n    )\n'%' '.join(anyn)
    # inserisco prima della chiusura di (network
    end=s.rfind(')', 0, k)
    s=s[:end]+cls+'  '+s[end:]
open(sys.argv[2],'w').write(s)
