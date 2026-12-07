hello = Hello, { $name }!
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
