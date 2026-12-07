use std::{fs,fmt::Write};
#[derive(Clone,Copy,Default)] pub struct Locale;
impl Locale {pub fn for_language(_: &str)->Option<Self>{None}}
pub fn preferred_languages()->Vec<String>{vec![]}
#[path="../original-i18n.rs"] mod original;
fn hex(s:&str)->String{if s.is_empty(){"-".into()}else{s.as_bytes().iter().map(|b|format!("{b:02x}")).collect()}}
fn main()->Result<(),Box<dyn std::error::Error>>{
 let base=std::env::var_os("CP_PORT_ROOT").map(std::path::PathBuf::from).unwrap_or_else(||std::path::PathBuf::from("validation/fluent"));let root=base.as_path();
 let english=r###"hello = Hello, { $name }!
number = { $n }
literal = { 1.00 } / { -0.50 } / { 0.001 }
missing = { $missing } / { missing-message } / { -missing-term } / { NUMBER(1) }
attribute = Main
    .title = Title { $name }
ref = A { attribute.title } B
-brand = C Port
    .gender = masculine
term = { -brand }
-case = { $case ->
    [acc] Accusative
   *[other] Default
}
term-arg = { -case(case: "acc") } / { -case }
term-selector = { -brand.gender ->
   [masculine] Masculine
  *[other] Other
}
select = { $gender ->
   [male] Male
   [female] Female
  *[other] Other
}
plural = { $n ->
   [0] exact-zero
   [zero] zero
   [one] one
   [two] two
   [few] few
   [many] many
  *[other] other
}
nested = { $gender ->
 [male] He has { $n ->
    [one] one item
   *[other] { $n } items
 }
 *[other] They have { $n } items
}
multiline =
    First
      Second

    Third
escape = { "\u0041\U01F680" } / { "\"quoted\"" }
cycle = { cycle }
"###;
 fs::write(root.join("runtime-en.ftl"),english)?;
 let persian="hello = سلام، { $name }!\n";fs::write(root.join("runtime-fa.ftl"),persian)?;
 let mut translations=original::Translations::new().add("en-US",english.to_owned()).add("fa",persian.to_owned());
 let tags:[&str;16]=["ar","ru","pl","fr","ja","zh","ko","cs","sl","pt-PT","pt","he","cy","br","da","lv"];
 for tag in tags{translations=translations.add(tag,english.to_owned());}translations.install();
 let mut rows=String::new();
 let mut emit=|lang:&str,id:&str,n:Option<f64>,text:Option<&str>|->Result<(),std::fmt::Error>{assert!(original::set_language(lang));let mut m=original::Message::new(id);if let Some(n)=n{m=m.arg("n",n).arg("count",n);}if let Some(t)=text{m=m.arg("name",t).arg("gender",t).arg("case",t);}writeln!(rows,"{lang}\t{id}\t{}\t{}\t{}",n.map_or("~".into(),|n|n.to_string()),text.map_or("~".into(),hex),hex(&m.to_string()))};
 for lang in ["en-US","fa"]{for id in ["hello","literal","missing","attribute","attribute.title","ref","term","term-arg","term-selector","select","nested","multiline","escape","cycle","not-installed"]{for text in [None,Some("male"),Some("رامین")]{emit(lang,id,Some(3.0),text)?;}}}
 for lang in std::iter::once("en-US").chain(std::iter::once("fa")).chain(tags){for n in [0.0,1.0,2.0,3.0,4.0,5.0,10.0,11.0,12.0,21.0,22.0,100.0,101.0,1.1,1.2,2.5,-1.0]{emit(lang,"plural",Some(n),None)?;}}
 let mut seed=42u64;for _ in 0..500 {seed=seed.wrapping_mul(6364136223846793005).wrapping_add(1);let n=f64::from_bits(seed);if n.is_finite(){emit("en-US","number",Some(n),None)?;}}
 fs::write(root.join("runtime-original.tsv"),rows)?;
 let mut counts=String::new();for item in fs::read_dir(root)?{let path=item?.path();if path.extension().is_none_or(|e|e!="ftl")||path.file_name().unwrap().to_string_lossy().starts_with("runtime-"){continue;}let source=fs::read_to_string(&path)?;let resource=match fluent_syntax::parser::parse(source.as_str()){Ok(r)=>r,Err((r,_))=>r};let(mut m,mut t,mut j)=(0,0,0);for e in resource.body{match e{fluent_syntax::ast::Entry::Message(_)=>m+=1,fluent_syntax::ast::Entry::Term(_)=>t+=1,fluent_syntax::ast::Entry::Junk{..}=>j+=1,_=>()}}writeln!(counts,"{}\t{m}\t{t}\t{j}",path.file_name().unwrap().to_string_lossy())?;}

 let mut rendered=String::new();
 for item in fs::read_dir(root)?{let path=item?.path();if path.extension().is_none_or(|e|e!="ftl")||path.file_name().unwrap().to_string_lossy().starts_with("runtime-"){continue;}
  let source=fs::read_to_string(&path)?;let resource=match fluent_syntax::parser::parse(source.as_str()){Ok(r)=>r,Err((r,_))=>r};original::Translations::new().add("en",source.clone()).install();
  for entry in resource.body{if let fluent_syntax::ast::Entry::Message(m)=entry{let mut ids=Vec::new();if m.value.is_some(){ids.push(m.id.name.to_owned());}for a in m.attributes{ids.push(format!("{}.{}",m.id.name,a.id.name));}for id in ids{writeln!(rendered,"{}\t{}\t{}",path.file_name().unwrap().to_string_lossy(),id,hex(&original::Message::new(&id).to_string()))?;}}}
 }
 fs::write(root.join("official-render-original.tsv"),rendered)?;

 let mut plural=String::new();for tag in intl_pluralrules::PluralRules::get_locales(intl_pluralrules::PluralRuleType::CARDINAL){let rule=intl_pluralrules::PluralRules::create(tag.clone(),intl_pluralrules::PluralRuleType::CARDINAL).expect("known locale");for n in [0.0,1.0,2.0,3.0,4.0,5.0,6.0,7.0,8.0,9.0,10.0,11.0,12.0,13.0,14.0,19.0,20.0,21.0,22.0,99.0,100.0,101.0,102.0,1000.0,1000000.0,0.1,0.5,1.1,1.2,1.5,2.1,3.14,21.1,-1.0]{for minimum in [0usize,1,2,3]{let mut p=intl_pluralrules::operands::PluralOperands::try_from(n).expect("finite numeric operand");if minimum>p.v{p.f*=10u64.pow((minimum-p.v)as u32);p.v=minimum;}let category=rule.select(p).expect("valid operands");writeln!(plural,"{tag}\t{n}\t{minimum}\t{category:?}")?;}}}fs::write(root.join("plural-original.tsv"),plural)?;
 let requests=["en","en-CA","en-GB","en-US","en-Latn","fr","fr-CA","sr","sr-RU","sr-Latn","sr-Cyrl","zh","zh-GB","zh-US","zh-HK","zh-Hant","zh-Hans","az-IR","az","fa-IR","de-DE","ru","und","bad-!"];
 let sets=[vec!["en-GB","en-US"],vec!["fr-FR","fr-CA","en"],vec!["sr-Latn-SR","sr-Cyrl-SR"],vec!["zh-Hans-CN","zh-Hant-TW"],vec!["az-Latn-AZ","az-Arab-IR"],vec!["fa","en-US"],vec!["de-AT","de-DE"],vec!["und","en","fr"]];let mut negotiation=String::new();for set in sets{let available:Vec<unic_langid::LanguageIdentifier>=set.iter().map(|s|s.parse().expect("valid language tag")).collect();for request in requests{let chosen=if let Ok(req)=request.parse::<unic_langid::LanguageIdentifier>(){let result=fluent_langneg::negotiate_languages(&[req],&available,None,fluent_langneg::NegotiationStrategy::Lookup);result.first().and_then(|x|available.iter().position(|a|a==*x))}else{None};writeln!(negotiation,"{}\t{request}\t{}",set.join(","),chosen.map_or("~".into(),|i|i.to_string()))?;}}fs::write(root.join("language-original.tsv"),negotiation)?;
 fs::write(root.join("syntax-rust-original.tsv"),counts)?;println!("Original CPUI Fluent runtime reference generated");Ok(())}
