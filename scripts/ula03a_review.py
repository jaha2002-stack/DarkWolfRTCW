"""Offline evidence only. Use campaign.txt and the console log from the same run."""
import collections, csv, math, re, sys
groups = collections.defaultdict(list)
sources = collections.defaultdict(dict)
live = collections.defaultdict(set)
epochs = {}
def xyz(line, key):
    return tuple(map(float, line.split(key+'=')[1].split()[:3]))
for line in open(sys.argv[1],encoding='utf-8-sig'):
    t = line.split()
    if line.startswith('ENTITY ') and t[3]=='light':
        radius = float(line.split(' range=')[1].split()[0])
        if radius>0:
            sources[t[1]][int(t[2])] = xyz(line,'xyz'), radius
    elif line.startswith('GROUP ') and 'status=REVIEW_REQUIRED' in line:
        groups[t[1]].append((line.split(' reason=')[1].split()[0], xyz(line,'anchor')))
for line in open(sys.argv[2],errors='replace'):
    a = re.search(r'ULA02_JOIN map=(\S+) epoch=(\d+)',line)
    if a: epochs[a[2]]=a[1]
    a = re.search(r'ULA02_ID (\d+):.*?bspHint=(\d+)',line)
    if a and a[1] in epochs: live[epochs[a[1]]].add(int(a[2]))
writer = csv.writer(sys.stdout,lineterminator='\n')
writer.writerow('map review sky owner outside one multiple live_overlap live_ids authored'.split())
for name, rows in sorted(groups.items()):
    counts = [0]*6
    for reason,pos in rows:
        if reason=='sky_conflict_or_incomplete': counts[0]+=1
        elif reason=='requires_owner': counts[1]+=1
        elif reason=='profile_needs_runtime_proof':
            nearby = {i for i,(p,r) in sources[name].items() if math.dist(pos,p)<=r}
            counts[2+min(len(nearby),2)]+=1
            counts[5]+=bool(nearby & live[name])
        else: raise ValueError(reason)
    assert sum(counts[:5])==len(rows)
    if not live[name]: counts[5]='NA'
    writer.writerow([name,len(rows),*counts,len(live[name]),len(sources[name])])
