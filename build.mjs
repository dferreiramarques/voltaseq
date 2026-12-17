import { mkdirSync, copyFileSync, cpSync, readFileSync, rmSync } from 'node:fs';
import vm from 'node:vm';
for(const page of ['index.html','voltaseq.html']) {
  const html=readFileSync(page,'utf8');
  for(const match of html.matchAll(/<script(?:\s[^>]*)?>([\s\S]*?)<\/script>/g)) if(match[1].trim())new vm.Script(match[1]);
}
for(const file of ['compose/schillinger.js','compose/panel.js','studio.js','product.js','instruments/craft.js','instruments/microfreak.js','instruments/sidstation.js','instruments/td3.js','instruments/volca.js'])new vm.Script(readFileSync(file,'utf8'),{filename:file});
new vm.Script(readFileSync('design-system/controls.js','utf8'),{filename:'design-system/controls.js'});
const gallery=readFileSync('design-system/index.html','utf8');
for(const match of gallery.matchAll(/<script(?:\s[^>]*)?>([\s\S]*?)<\/script>/g))if(match[1].trim())new vm.Script(match[1]);
mkdirSync('dist',{recursive:true});
rmSync('dist/design-system.html',{force:true});
for(const file of ['index.html','voltaseq.html','product.css','product.js','studio.css','studio.js','LICENSE','THIRD-PARTY-NOTICES.md'])copyFileSync(file,'dist/'+file);
cpSync('images','dist/images',{recursive:true});
cpSync('instruments','dist/instruments',{recursive:true});
cpSync('compose','dist/compose',{recursive:true});
console.log('Built VoltaSeq Studio: sequencer and 5 instrument editors. Repository-only design system validated and excluded from the app build.');
