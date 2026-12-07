; Идентификаторы (обычно переменные)
(identifier) @variable

; 1. Левая часть присваивания (identifier или path) как `function`
; Используем якоря "." чтобы убедиться, что это непосредственный ребенок binary_expression
(binary_expression
  . _ @function
  . "=")

; 2. Строки и числа
(const_string) @string
(const_number) @number
(paragrapth) @string
(cat_string) @string

; old:
; (heredoc_language) @label
; (heredoc_tag) @label
; (heredoc_end) @label

; Heredoc-литералы: \lang\TAG<any text>\TAG
; Тело подсвечивается через queries/injections.scm (инъекция языка `lang`)
; Разделители \lang\TAG и \TAG — одна группа: @punctuation.delimiter
; (семантически это разделители, в большинстве тем рендерятся приглушённо,
; в отличие от @label). Смежные куски с одинаковым capture выглядят как
; единый маркер.
(heredoc
  . "\\" @punctuation.delimiter
  . (heredoc_language) @punctuation.delimiter
  . "\\" @punctuation.delimiter
  . (heredoc_tag) @punctuation.delimiter
  (heredoc_end) @punctuation.delimiter)
(heredoc_content) @none

; 3. Prefix оператор @ (вместе с child) как `variable.parameter`
; Сначала матчим сам узел, если он начинается с "@"
(prefix_expression
  . "@"
  . (_) @variable.parameter) @variable.parameter

; 4. Операторы
; У binary_expression и postfix_expression оператор — единственный
; анонимный токен-ребёнок (операнды всегда именованные узлы).
; `_` матчит любой узел, включая анонимные токены, `(_)` — только
; именованные. Поэтому оператор берём по позиции через якоря ".",
; не перечисляя токены и не подсвечивая операнды.
; binary_expression: (операнд, оператор, операнд)
(binary_expression
  . (_)
  . _ @operator
  . (_))

; postfix_expression: (операнд, оператор)
(postfix_expression
  . (_)
  . _ @operator)

; Операторы prefix_expression ("@" обрабатывается в паттерне 3)
[
  "$" "&"
] @operator

; Backtick литерала дерева `{...}
(tree
  "`") @punctuation.special

; 5. Комменты
(comment) @comment

; Пути (выглядят как строки или специальные константы)
(path) @string.special

; Скобки для списков и групп
[
  "(" ")"
  "[" "]"
  "{" "}"
] @punctuation.bracket


