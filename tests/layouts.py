import re,glob,math
seen={}
for f in sorted(glob.glob('logs/*/crims*.log')):
    day=re.search(r'2026-(\d\d-\d\d)',f).group(1); site=None
    for l in open(f,encoding='utf-8',errors='replace'):
        m=re.search(r'secure: ordered, site (\w+)',l)
        if m: site=m.group(1)
        m=re.match(r'(\S+) \w+ +track: 0\.0 P0\.0,0\.0\S* Y\S+(.*)',l)
        if m and site:
            p=[(k,s,float(x),float(y)) for k,s,x,y in re.findall(r'([GC])\d+([*!]*):(-?[\d.]+),(-?[\d.]+)',m[2])]
            seen[(site,m[1])]=p   # same start saved twice counts once
def fit(a,b): # best shift of a onto b by customers
    A=[q[2:] for q in a if q[0]=='C']; B=[q[2:] for q in b if q[0]=='C']; best=(0,0,0)
    for p in A:
        for q in B:
            dx,dy=q[0]-p[0],q[1]-p[1]
            n=sum(any(math.hypot(u[0]+dx-v[0],u[1]+dy-v[1])<.35 for v in B) for u in A)
            if n>best[0]: best=(n,dx,dy)
    return best,len(A)
site='298A7957'; v=[(k[1],p) for k,p in seen.items() if k[0]==site]
print(len(seen),'orders with places,',len(v),'in',site)
ref=max(v,key=lambda x:sum(q[0]=='C' for q in x[1]))[1]
posts=[]; rows=[]
for t,p in sorted(v,key=lambda x:x[0]):
    (n,dx,dy),c=fit(p,ref)
    if n<5: rows.append((t,f'not lined up ({n} of {c})',[])); continue
    g=[(q[2]+dx,q[3]+dy) for q in p if q[0]=='G']; ids=[]
    for x in g:
        i=next((i for i,o in enumerate(posts) if math.hypot(o[0]-x[0],o[1]-x[1])<1),None)
        if i is None: posts.append([x[0],x[1],0]); i=len(posts)-1
        posts[i][2]+=1; ids.append(i)
    rows.append((t,f'{n} of {c}',sorted(ids)))
for r in rows: print(*r)
for i,p in enumerate(posts): print('spot',i,'%.1f %.1f'%(p[0],p[1]),'times',p[2])
