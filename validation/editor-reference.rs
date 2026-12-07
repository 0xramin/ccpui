use std::{fs,fmt::Write};
#[path="../../cpui/crates/cpui/src/edit.rs"] mod edit;
fn main()->Result<(),Box<dyn std::error::Error>>{
 let root=std::path::Path::new("outputs/cpui-c-port");
 let mut data=format!("/* Generated from Rust char::is_alphanumeric, Unicode {:?}.\n * Unicode data; see third_party/libgrapheme/LICENSE. Generator: validation/editor-reference.rs. */\nstatic const uint32_t cp_alphanumeric[][2]={{\n",char::UNICODE_VERSION);
 let mut first=None; for n in 0..=0x110000 {let yes=char::from_u32(n).is_some_and(char::is_alphanumeric);match(first,yes){(None,true)=>first=Some(n),(Some(a),false)=>{writeln!(data,"{{0x{a:x},0x{:x}}},",n-1)?;first=None;},_=>()}}
 data.push_str("};\n");fs::write(root.join("src/alphanumeric_data.h"),data)?;
 let corpus=["", "hello,   world!", "a...b__c", "can't won't 12.34", "سلام، دنیا! فارسی ۱۲۳", "abc אבג! xyz", "中文、日本語。", "e\u{301} test", "👩\u{200d}💻 42 🚀", "\r\n hi\t there", "किताब पुस्तक", "a\u{200d}b _42_", "\u{345} \u{2160} \u{b2} \u{1e4d0}"];
 let mut t=String::new();for text in corpus {let hex=text.as_bytes().iter().map(|b|format!("{b:02x}")).collect::<String>();let hex=if hex.is_empty(){"-"}else{&hex};for at in 0..=text.len(){if !text.is_char_boundary(at){continue;}let w=edit::word_at(text,at);writeln!(t,"{hex}\t{at}\t{}\t{}\t{}\t{}",edit::prev_word(text,at),edit::next_word(text,at),w.start,w.end)?;}}
 fs::write(root.join("validation/editor-words-original.tsv"),t)?;Ok(())}

