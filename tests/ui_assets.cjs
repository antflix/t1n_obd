'use strict';
const fs=require('node:fs'),path=require('node:path');
// Serve the exact shared build outputs in browser fixtures.
module.exports=function serveShared(url,res){
  const assets={'/t1n-data.js':['t1n-data.js','application/javascript'],'/t1n-ui.js':['t1n-ui.bundle.js','application/javascript'],'/t1n-ui.css':['t1n-ui.css','text/css']};
  const asset=assets[url.pathname];if(!asset)return false;
  res.setHeader('Content-Type',asset[1]+'; charset=utf-8');res.end(fs.readFileSync(path.join(__dirname,'../firmware/sdcard',asset[0])));return true;
};
