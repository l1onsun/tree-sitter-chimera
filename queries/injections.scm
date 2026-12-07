; Heredoc-литералы: \lang\TAG<any text>\TAG
; Тело парсится языком `lang`:
;   \python\PYTHON
;   import sys   <-- подсветка python
;   \PYTHON
(heredoc
  (heredoc_language) @injection.language
  (heredoc_content) @injection.content)
