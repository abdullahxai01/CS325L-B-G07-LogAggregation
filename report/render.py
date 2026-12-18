import tempfile
tmp=tempfile.TemporaryDirectory()
from pathlib import Path
import re,html,ctypes as ct
from reportlab.pdfgen.canvas import Canvas
from reportlab.lib.pagesizes import A4
from reportlab.lib.colors import HexColor
from reportlab.pdfbase import pdfmetrics as pm
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.platypus import Paragraph,Table,TableStyle
from reportlab.lib.styles import ParagraphStyle
for n,s in [('D',''),('DB','-Bold')]:pm.registerFont(TTFont(n,'/usr/share/fonts/truetype/dejavu/DejaVuSans'+s+'.ttf'))
pm.registerFontFamily('D',normal='D',bold='DB')
navy='#14314B';teal='#006B65';text='#20374B'
def graph(file):
 r=ct.CDLL('librsvg-2.so.2');ca=ct.CDLL('libcairo.so.2')
 ptr=ct.c_void_p
 def call(lib,name,result,args,*vals):
  f=getattr(lib,name);f.restype=result;f.argtypes=args;return f(*vals)
 h=call(r,'rsvg_handle_new_from_file',ptr,[ct.c_char_p,ptr],str(file).encode(),None)
 surf=call(ca,'cairo_image_surface_create',ptr,[ct.c_int]*3,0,2880,1680)
 ctx=call(ca,'cairo_create',ptr,[ptr],surf)
 call(ca,'cairo_scale',None,[ptr,ct.c_double,ct.c_double],ctx,3,3)
 assert call(r,'rsvg_handle_render_cairo',ct.c_int,[ptr,ptr],h,ctx)
 out=tmp.name+'/b7-chart-'+file.stem+'.png'
 assert not call(ca,'cairo_surface_write_to_png',ct.c_int,[ptr,ct.c_char_p],surf,out.encode())
 return out
import csv,pymupdf as pdf
from io import BytesIO
buf=BytesIO()
c=Canvas(buf,pagesize=A4)
def label(x,y,s,size=10,color=navy,font='DB'):
 c.setFillColor(HexColor(color));c.setFont(font,size);c.drawString(x,y,s)
def page(section,title):
 global y
 if c.getPageNumber()>1 or section!='GROUP B7':c.showPage()
 label(48,787,'CS-325L    /    BSCS V-B                                      '+section,10,teal)
 label(48,735,title,23)
 c.setStrokeColor(HexColor(teal));c.line(48,711,547,711)
 label(48,32,'B7     /     OPERATING SYSTEMS LAB                                          GROUP REVIEW',9,teal)
 y=685
def block(h,t):
 global y
 label(48,y,h,12,teal)
 p=Paragraph(html.escape(t),ParagraphStyle('body',fontName='D',fontSize=10.5,leading=16,textColor=HexColor(text)))
 y-=p.wrap(498,800)[1]+10;p.drawOn(c,48,y);y-=30
 assert y>25,y
page('GROUP B7','Log Aggregation Pipeline')
label(48,629,'Operating Systems Lab',19,teal)
label(48,594,'Deliverable 2    /    Integrated group report',13)
for i,(name,reg,role) in enumerate([('Zohaib Hayat','ID pending','Collector'),('Yasir Hadi','ID pending','Parser and Filter'),('Muhammad Abdullah Akram','242788','Storage and Alerting')]):
 yy=490-i*58
 label(48,yy,name,11);label(260,yy,reg,10,teal);label(360,yy,role,10)
y=260
block('Reading guide','System design and IPC open the report. Each module pairs implementation decisions with measurements. The original six-page Storage chapter follows the Parser results. The closing sections cover kernel validation, integration and reproduction.')
block('Review status','Member confirmations and desktop screenshots are pending. Measurements are drawn from repository data. Automated tests and manual demonstrations are identified separately.')
page('SYSTEM DESIGN','From source files to alerts')
block('Purpose','Two log sources feed a single searchable archive. The pipeline timestamps records, assigns identities, filters by severity and surfaces critical events. A shared Qt window controls the run and monitors each stage.')
for i,s in enumerate(['Collector','Parser + Filter','Storage + Alerts']):
 x=48+176*i;c.setFillColor(HexColor(navy));c.roundRect(x,520,145,49,6,fill=1,stroke=0);label(x+15,540,s,11,'#ffffff')
 if i<2:label(x+149,538,'→',17,teal)
label(65,582,'raw_logs   →',10,teal);label(236,582,'parsed_logs   →',10,teal)
label(68,493,'←    pipeline_status returns queue depth, stored count and errors',10,teal)
y=444
block('M1–M2   /   Process boundaries','The launcher starts three parents. Each forks and executes a worker with a private anonymous pipe. Named FIFOs link the stages in a private run directory. Raw records carry source, timestamp and message. Parsed records carry ID, timestamp, severity and message. Escaping protects separators and newlines.')
block('M3–M5   /   Flow control','Signal handlers set flags so the appropriate threads perform reload and flush work. Each parent uses a 32-entry ring with a mutex and unnamed semaphores counting free slots and available records. A full queue blocks the producer. A slow archive can therefore slow intake.')
block('M6–M7   /   Observability','Scheduling controls change service order. The cache changes eviction choices. The desktop launches the pipeline, displays counts and policy graphs and supports archive search. Linux process controls and xv6 scheduler experiments run separately.')
for i,(name,owner,roles,policy,ui,cols,reading) in enumerate([
('collector','Zohaib Hayat','The worker reads two files, timestamps each line and identifies its source. Reader consumes the private pipe. Forwarder writes raw_logs and the stage receives pipeline_status from Storage.','FCFS drains A before B. Round Robin rotates after a configurable number of complete records while retaining file offsets. A blocked input can delay rotation.','Use the dashboard to select files and compare source progress with the queue snapshot. SIGINT stops intake so accepted records can drain.',['Jobs','FCFS','RR'],'At 200 jobs RR adds 107.155 ms of mean wait. Rotation lets the second source start earlier, but repeated turns can delay completion.'),
('parser','Yasir Hadi','The worker decodes raw_logs and assigns severity. The Parser and Filter threads exchange records through their bounded queue. Accepted records travel through parsed_logs with stable source-prefixed IDs.','FIFO forwards immediately. SJF ranks by message bytes. Priority ranks CRITICAL first and UNKNOWN last. Both reorder up to 16 records, closing early at EOF or after an idle check of at least 20 ms. Arrival breaks ties.','SIGUSR1 requests a filter reload. Invalid input preserves the active configuration. Check the dashboard reload response, filter counts and resulting archive.',['Jobs','SJF','Priority'],'At 200 jobs SJF saves 133.755 ms of mean wait. Priority instead serves urgent jobs first. Message length is only a cost estimate.')]):
 page('MODULE 0'+str(i+1),['Collector','Parser and Filter'][i])
 block(owner+'   /   M1–M2 and M4–M5',roles)
 block('M3 and M7   /   Control and inspection',ui)
 block('M6   /   Service order',policy)
 block('Integration checks','Trace a record from each source through the archive. Exercise empty files, escaped delimiters and malformed input. Compare accepted and rejected counts after a filter change. Check that interrupted runs reap workers and remove named pipes.')
 block('Experiment design','experiments/run.cpp restarts seed 701 at each size. Jobs arrive with gaps of 0–3 simulated ms and bursts of 1–10 ms. Priority ranges from 1 to 5. RR uses 2 ms. Wait equals completion minus arrival minus burst. Identical inputs isolate policy effects.')
 page('MEASUREMENTS',name.title()+' scheduling')
 block('Mean waiting time   /   simulated milliseconds','Each row averages the waits for one generated workload. These values describe a simulation. Live file I/O and thread delays are outside the model.')
 rows=list(csv.reader(open('experiments/'+name+'_results.csv')))
 for j,row in enumerate([cols]+rows[1:]):
  for k,v in enumerate(row[:3]):label(66+k*165,579-22*j,v,10,teal if not j else navy)
 c.drawImage(graph(Path('graphs/'+name+'.svg')),50,161,480,280)
 y=133;block('Interpretation',reading)
page('KERNEL','Scheduling and CPU accounting')
block('Two verified routes','The project snapshot 92a49f7 matches MIT fa2ddcb7 in source content. Extra documentation, patch files and two script modes differ. Member patches in order 3, 1, 2 reproduced the combined source. The combined image booted under QEMU with one and three CPUs.')
block('23   /   getruntime','Local timer interrupts credit the running process. Dispatch resets slice usage independently. On one CPU the reading rose from 4 to 9 and held at 9 across a five-tick pause. The child read 1. On three CPUs the readings were 0, 4, 4 and child 0. Tick sampling limits precision.')
block('24   /   setlogquantum','Valid slices span 1–100 ticks. testquantum single produced ABBBABBBAAAA with B using three ticks. Both configurations rejected −1, 0 and 101.')
block('25   /   setlogpriority','Runnable priorities span 0–10. Higher wins with rotating ties. testpriority single produced BCBCBCBCBCBCAAAAAA. Both configurations rejected −1 and 11. Strict priority can starve lower priorities.')
block('Evidence and limits','All six checks passed in report/testing/group-xv6.log. Multiple CPUs permit simultaneous execution, so those tests check counts and completion. xv6/TEST_RESULTS.txt records an earlier strict trace failure. User-space sampling can cross an interrupt.')
page('INTEGRATION','Pause, testing and reproduction')
block('Shared process group','The launcher verifies membership before releasing the startup gate. Workers inherit the group. The GUI and launcher stay outside. SIGSTOP pauses the group and Linux task states confirm suspension. A shared memory page retains queue snapshots. SIGCONT resumes execution before a paused shutdown.')
block('Experiment','The Storage chapter includes the original pause table and graph. Across 20 trials per size, 16 workers took 0.930 ms individually versus 0.680 ms by group to confirm. At 32 the corresponding means were 1.067 and 1.320 ms. A single group request does not guarantee faster confirmation.')
block('Linux evidence',Path('report/testing/summary.txt').read_text().strip())
block('Reproduce from the repository root','Use Linux, g++, Make, Python 3, CMake and Qt 6. Run make clean, make check, make run and make run-gui. For qmake use app/B7.pro after building the processes. Run make test-extra in a disposable copy. Use bash tests/verify_combined.sh with Git history, RISC-V GCC and QEMU.')
block('Contribution record','3949648 records Hayat’s project files and b8eb6e2 records Yasir Hadi’s Parser and Filter work. Abdullah’s supplied Storage, runtime patch and test records are preserved. Individual ownership of shared changes and the two scheduler diffs needs confirmation. Codex assisted integration, testing and reporting. Screenshots remain pending.')
page('VALIDATION','Evidence and outstanding checks')
block('M1–M2   /   Process and IPC tests passed','All three parents handled missing executables, fork failure, signal termination and interrupted waits. Tests checked pipe draining, FIFO permissions and cleanup, empty input, malformed records and backpressure.')
block('M3–M5   /   Signals and synchronization passed','Tests covered worker-directed interrupts, blocked reads, filter reload, archive flush, partial thread startup and full queues. A slow Forwarder caused backpressure without losing records. After interrupted intake, the archive matched the accepted prefix.')
block('M6   /   Policy checks passed','The independent checker recomputed all three algorithm CSVs and validated plotted points. Twelve live combinations passed. Two larger RR runs paired SJF with FIFO and Priority with LRU. Each verified 12,000 records, 11,936 evictions and one CRITICAL alert.')
block('Reproduction notes','See group-final.log under report/testing. The first run found a stale module path in M1. The next timed out during concurrent compilation. Cleaning the scratch directory while those jobs exited also disrupted their Qt dependency files. The sequential run supersedes those attempts. group-qmake.log records the separate Qt build.')
block('Specification review','B7_Specification_Editable.docx lists getruntime and testruntime. The PDF and Updated DOCX specify getwritecount and testwritecount. This report follows the editable version and the supplied implementation. Confirm the approved version and the separate Deliverable 2 instructions.')
block('Manual checks pending','On a physical display inspect scaling, graph labels and search focus. Capture actual alert, reload, flush, paused and resumed states. Confirm Stop and archive search after completion and interruption. See report/Submission.md.')
c.save()
src=pdf.open(stream=buf.getvalue(),filetype='pdf')
out=pdf.open()
out.insert_pdf(src,to_page=5)
out.insert_pdf(pdf.open('report/Abdullah-242788.pdf'))
out.insert_pdf(src,from_page=6)
assert len(out)==15
out.save('report/B7.pdf',garbage=4,deflate=True)
for p in out:print(p.number+1,p.rect,len(p.get_text()))
