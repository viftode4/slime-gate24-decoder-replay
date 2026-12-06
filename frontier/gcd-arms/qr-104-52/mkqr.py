import json
p=103
def pmod(a,b):
    db=b.bit_length()
    while a.bit_length()>=db: a^=b<<(a.bit_length()-db)
    return a
def pgcd(a,b):
    while b: a,b=b,pmod(a,b)
    return a
qr={(i*i)%p for i in range(1,p)}
e=sum(1<<r for r in qr)
g=pgcd((1<<p)|1,e)
print("deg g",g.bit_length()-1)
if g.bit_length()-1!=51:
    g=pgcd((1<<p)|1,e|1)
    print("deg g'",g.bit_length()-1)
gc=[(g>>i)&1 for i in range(g.bit_length())]
n=p; k=52
rows=[]
for i in range(k):
    r=0
    for j,c in enumerate(gc):
        if c: r|=1<<(i+j)
    rows.append(r)
# extend with overall parity -> n=104
rows=[r|((bin(r).count('1')&1)<<103) for r in rows]
N=104
# systematic: gaussian elimination, choose info columns greedily (permute)
cols=list(range(N)); piv=[]
M=rows[:]
r=0; pivcols=[]
for c in range(N):
    for i in range(r,k):
        if M[i]>>c&1:
            M[r],M[i]=M[i],M[r]; break
    else: continue
    for i in range(k):
        if i!=r and M[i]>>c&1: M[i]^=M[r]
    pivcols.append(c); r+=1
    if r==k: break
rest=[c for c in range(N) if c not in pivcols]
order=pivcols+rest   # new col index -> old col
def perm(v): return sum(((v>>old)&1)<<new for new,old in enumerate(order))
G=[perm(v) for v in M]
# H=[A|I]: G=[I|B], H=[B^T|I]
B=[[ (G[i]>>(k+j))&1 for j in range(N-k)] for i in range(k)]
H=[]
for j in range(N-k):
    v=0
    for i in range(k):
        if B[i][j]: v|=1<<i
    v|=1<<(k+j); H.append(v)
for h in H:
    for gg in G: assert bin(h&gg).count('1')%2==0
d=min(bin(sum(G[i] for i in range(k) if m>>i&1)).count('1') for m in range(1,1<<0) ) if 0 else None
json.dump(dict(n=N,k=k,bit_order="extended quadratic residue (104,52) systematic",checks=[format(h,'x') for h in H],generator=[format(v,'x') for v in G]),open('qr-104-52.json','w'))
print("ok",len(H),len(G))
