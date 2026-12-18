"""Export each presentation PDF page as an individual Full HD PNG for video editing."""
from argparse import ArgumentParser
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import pymupdf

HERE=Path(__file__).resolve().parent

def main():
 parser=ArgumentParser(description=__doc__)
 parser.add_argument('--pdf',type=Path,default=HERE/'Prakiva-Executive-Briefing.pdf')
 parser.add_argument('--output-dir',type=Path,default=HERE/'slides-png')
 args=parser.parse_args()
 args.output_dir.mkdir(parents=True,exist_ok=True)
 with pymupdf.open(args.pdf) as document:
  assert len(document)==18, 'Expected the complete 18-slide presentation.'
  images=[]
  for number,page in enumerate(document,1):
   assert abs(page.rect.width/page.rect.height-16/9)<.01
   pixmap=page.get_pixmap(matrix=pymupdf.Matrix(1920/page.rect.width,1080/page.rect.height),alpha=False)
   assert (pixmap.width,pixmap.height)==(1920,1080)
   target=args.output_dir/f'slide-{number:02d}.png'
   pixmap.save(target);images.append(target)
 with ZipFile(args.output_dir.parent/'Prakiva-Presentation-PNGs.zip','w',ZIP_DEFLATED) as archive:
  for target in images:archive.write(target,target.name)
 print(f'Exported {len(images)} individual 1920 x 1080 PNGs to {args.output_dir}')

if __name__=='__main__':main()
