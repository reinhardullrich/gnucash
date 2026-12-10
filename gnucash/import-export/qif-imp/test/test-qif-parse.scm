(use-modules (gnucash app-utils))
(use-modules (srfi srfi-64))
(use-modules (tests srfi64-extras))
(use-modules (gnucash qif-import))
(use-modules (gnucash string))

(define (run-test)
  (test-runner-factory gnc:test-runner)
  (test-begin "test-qif-imp")
  (test-qif-parse:fix-year)
  (test-qif-parse:parse-acct-type)
  (test-qif-parse:parse-cleared-field)
  (test-qif-parse:parse-action-field)
  (test-qif-parse:check-date-format)
  (test-qif-parse:parse-date/format)
  (test-qif-parse:check-number-format)
  (test-qif-parse:parse-number/format)
  (test-qif-parse:check-number-formats)
  (test-qif-parse:parse-numbers/format)
  (test-qif-split:parse-category)
  (test-split-allocations)
  (test-amount-fields)
  (test-end "test-qif-imp"))

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;; qif-parse.scm
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;


;; the following isn't exported but can be tested anyway!
(define qif-parse:fix-year
  (@@ (gnucash qif-import) qif-parse:fix-year))
(define qif-parse:parse-acct-type
  (@@ (gnucash qif-import) qif-parse:parse-acct-type))
(define qif-parse:parse-cleared-field
  (@@ (gnucash qif-import) qif-parse:parse-cleared-field))
(define qif-split:parse-category
  (@@ (gnucash qif-import) qif-split:parse-category))
(define qif-parse:parse-action-field
  (@@ (gnucash qif-import) qif-parse:parse-action-field))
(define qif-parse:check-date-format
  (@@ (gnucash qif-import) qif-parse:check-date-format))
(define qif-parse:parse-date/format
  (@@ (gnucash qif-import) qif-parse:parse-date/format))
(define qif-parse:check-number-format
  (@@ (gnucash qif-import) qif-parse:check-number-format))
(define qif-parse:parse-number/format
  (@@ (gnucash qif-import) qif-parse:parse-number/format))
(define qif-parse:check-number-formats
  (@@ (gnucash qif-import) qif-parse:check-number-formats))
(define qif-parse:parse-numbers/format
  (@@ (gnucash qif-import) qif-parse:parse-numbers/format))


(define (test-qif-parse:fix-year)

  (test-equal "qif-parse:fix-year 1998"
    1998
    (qif-parse:fix-year "1998" 50))

  (test-equal "qif-parse:fix-year ' 0 = 2000"
    2000
    (qif-parse:fix-year "' 0" 50))

  (test-equal "qif-parse:fix-year 98>50 = 1998"
    1998
    (qif-parse:fix-year "98" 50))

  (test-equal "qif-parse:fix-year 48<50 = 2048"
    2048
    (qif-parse:fix-year "48" 50))

  (test-equal "qif-parse:fix-year 19134 = 2034"
    2034
    (qif-parse:fix-year "19134" 50))

  (test-equal "qif-parse:fix-year 102 = 2002"
    2002
    (qif-parse:fix-year "102" 50)))





(define (test-qif-parse:parse-acct-type)
  (test-equal "qif-parse:parse-acct-type ccard"
    (list 3)
    (qif-parse:parse-acct-type "ccard" #f #f))

  (test-equal "qif-parse:parse-acct-type oth s"
    (list 2 0 1)
    (qif-parse:parse-acct-type "oth s" #f #f))

  (test-equal "qif-parse:parse-acct-type zzz"
    (list 0)
    (qif-parse:parse-acct-type "zzz" (const #f) #f)))





(define (test-qif-parse:parse-cleared-field)
  (test-equal "qif-parse:parse-cleared-field xx = reconciled"
    'reconciled
    (qif-parse:parse-cleared-field "xx" (const #f) #f))

  (test-equal "qif-parse:parse-cleared-field cc = cleared"
    'cleared
    (qif-parse:parse-cleared-field "cc" (const #f) #f))

  (test-equal "qif-parse:parse-cleared-field !! = budgeted"
    'budgeted
    (qif-parse:parse-cleared-field "!!" (const #f) #f))

  (test-equal "qif-parse:parse-cleared-field qq = #f"
    #f
    (qif-parse:parse-cleared-field "qq" (const #f) #f)))





(define (test-qif-parse:parse-action-field)
  (test-equal "qif-parse:parse-action-field BuY"
    'buy
    (qif-parse:parse-action-field "BuY" (const #f) #f))

  
  (test-equal "qif-parse:parse-action-field WithDrwX"
    'xout
    (qif-parse:parse-action-field "WithDrwX" (const #f) #f))

  (test-equal "qif-parse:parse-action-field k.gewspx"
    'cgshortx
    (qif-parse:parse-action-field "k.gewspx" (const #f) #f)))





(define (test-qif-parse:check-date-format)

  (test-equal "qif-parse:check-date-format 20/02/1981"
    '(d-m-y)
    (qif-parse:check-date-format
     "20/02/1981"
     '(d-m-y y-m-d y-d-m m-d-y)))

  (test-equal "qif-parse:check-date-format 12/02/1981"
    '(d-m-y m-d-y)
    (qif-parse:check-date-format
     "12/02/1981"
     '(d-m-y y-m-d y-d-m m-d-y)))

  (test-equal "qif-parse:check-date-format 1979/03/03"
    '(y-m-d y-d-m)
    (qif-parse:check-date-format
     "1979/03/03"
     '(d-m-y y-m-d m-d-y y-d-m)))

  (test-equal "qif-parse:check-date-format 03/03/79"
    '(d-m-y m-d-y)
    (qif-parse:check-date-format
     "03/03/79"
     '(d-m-y y-m-d m-d-y y-d-m)))

  (test-equal "qif-parse:check-date-format 03121984"
    '(d-m-y m-d-y)
    (qif-parse:check-date-format
     "03121984"
     '(d-m-y y-m-d m-d-y y-d-m)))

  (test-equal "qif-parse:check-date-format 19790303"
    '(y-m-d y-d-m)
    (qif-parse:check-date-format
     "19790303"
     '(d-m-y y-m-d m-d-y y-d-m))))




(define (test-qif-parse:parse-date/format)
  (test-equal "February 31 has no valid date format" '()
    (qif-parse:check-date-format "02/31/2025" '(m-d-y d-m-y y-m-d y-d-m)))
  (test-equal "non-leap February 29 is rejected" #f
    (qif-parse:parse-date/format "02/29/2025" 'm-d-y))
  (test-equal "valid February 29 in a short year" '(29 2 2000)
    (qif-parse:parse-date/format "02/29/00" 'm-d-y))

  (test-equal "qif-parse:parse-date/format ok"
    (list 31 01 1981)
    (qif-parse:parse-date/format "31/01/81" 'd-m-y))

  (test-equal "qif-parse:parse-date/format error"
    #f
    (qif-parse:parse-date/format "31/01/81" 'm-d-y)))




(define (test-qif-parse:check-number-format)

  (test-equal "test-qif-parse:check-number-format 1,00"
    '(comma)
    (qif-parse:check-number-format "1,00" '(comma integer decimal)))

  (test-equal "test-qif-parse:check-number-format 999"
    '(comma integer decimal)
    (qif-parse:check-number-format "999" '(comma integer decimal)))
  
  (test-equal "test-qif-parse:check-number-format 999.20"
    '(decimal)
    (qif-parse:check-number-format "999.20" '(comma integer decimal)))

  (test-equal "test-qif-parse:check-number-format 9.200,99"
    '(comma)
    (qif-parse:check-number-format "9.200,99" '(comma integer decimal)))

  (test-equal "test-qif-parse:check-number-format $1000"
    '(comma integer decimal)
    (qif-parse:check-number-format "$1000" '(comma integer decimal))))




(define (test-qif-parse:parse-number/format)
  (test-equal "whitespace preserves signed split amounts" '(25/2 -25/2)
    (qif-parse:parse-numbers/format '(" 12.50" "-12.50 ") 'decimal))
  (test-equal "qif-parse:parse-number/format 1,23"
    123/100
    (qif-parse:parse-number/format "1,23" 'comma))

  (test-equal "qif-parse:parse-number/format 1,234.00"
    1234
    (qif-parse:parse-number/format "1,234.00" 'decimal))

  (test-equal "qif-parse:parse-number/format -1234"
    -1234
    (qif-parse:parse-number/format "-1234" 'integer))

  (test-equal "qif-parse:parse-number/format 1234-"
    -1234
    (qif-parse:parse-number/format "1234-" 'integer))

  (test-equal "qif-parse:parse-number/format 1234"
    1234
    (qif-parse:parse-number/format "1234" 'integer))

  )



(define (test-qif-parse:check-number-formats)
  (test-equal "qif-parse:check-number-formats 1,000 2,000 300"
    '(comma)
    (qif-parse:check-number-formats '("1,00" "2,00" "300,00")
                                    '(decimal comma integer)))

  (test-equal "qif-parse:check-number-formats 10.50 20.54"
    '(decimal)
    (qif-parse:check-number-formats '("10.50" "20.54")
                                    '(decimal comma integer)))

  (test-equal "qif-parse:check-number-formats 1234.00 #f"
    '(comma)
    (qif-parse:check-number-formats '("123,45" #f)
                                    '(decimal comma integer)))

  (test-equal "qif-parse:check-number-formats 1234 4567"
    '(decimal comma integer)
    (qif-parse:check-number-formats '("1234" "4567")
                                    '(decimal comma integer))))

(define (test-qif-parse:parse-numbers/format)
  (test-equal "qif-parse:parse-numbers/format 1,00 2,00 300,00"
    '(1 2 300)
    (qif-parse:parse-numbers/format '("1,00" "2,00" "300,00")
                                    'comma))

  (test-equal "qif-parse:parse-numbers/format 1,00 2,50 3,99"
    '(1 5/2 399/100)
    (qif-parse:parse-numbers/format '("1,00" "2,50" "3,99")
                                    'comma))

  (test-equal "qif-parse:parse-numbers/format 1.00 2.00 300.00"
    '(1 2 300)
    (qif-parse:parse-numbers/format '("1.00" "2.00" "300.00")
                                    'decimal))

  (test-equal "qif-parse:parse-numbers/format 1 2 300"
    '(1 2 300)
    (qif-parse:parse-numbers/format '("1" "2" "300")
                                    'integer))
  
  (test-equal "qif-parse:parse-numbers/format 1 * 300"
    #f
    (qif-parse:parse-numbers/format '("1" "*" "300")
                                    'integer))

  (test-equal "qif-parse:parse-numbers/format 1 #f 300"
    '(1 0 300)
    (qif-parse:parse-numbers/format '("1" #f "300")
                                    'integer)))

(define (test-qif-split:parse-category)
  
  (test-equal "qif-split:parse-category [Transfer]/Class"
    '("Transfer" #t "Class" #f #f #f)
    (qif-split:parse-category #f "[Transfer]/Class"))

  (test-equal "qif-split:parse-category Category/Class"
    '("Category" #f "Class" #f #f #f)
    (qif-split:parse-category #f "Category/Class"))

  (test-equal "qif-split:parse-category Category"
    '("Category" #f "" #f #f #f)
    (qif-split:parse-category #f "Category"))

  (test-equal "qif-split:parse-category [Transfer]"
    '("Transfer" #t "" #f #f #f)
    (qif-split:parse-category #f "[Transfer]"))

  (test-equal "qif-split:parse-category Category/|miscx-category"
    '("Category" #f "" "miscx-category" #f "")
    (qif-split:parse-category #f "Category/|miscx-category"))

  (test-equal "qif-split:parse-category Category/Class|miscx-category"
    '("Category" #f "Class" "miscx-category" #f "")
    (qif-split:parse-category #f "Category/Class|miscx-category"))

  (test-equal "qif-split:parse-category [Transfer]/Class|miscx-category"
    '("Transfer" #t "Class" "miscx-category" #f "")
    (qif-split:parse-category #f "[Transfer]/Class|miscx-category"))

  (test-equal "qif-split:parse-category [Transfer]/Class|miscx-category/miscx-class"
    '("Transfer" #t "Class" "miscx-category" #f "miscx-class")
    (qif-split:parse-category #f "[Transfer]/Class|miscx-category/miscx-class"))

  (test-equal "qif-split:parse-category Category/|[miscx-account]"
    '("Category" #f "" "miscx-account" #t "")
    (qif-split:parse-category #f "Category/|[miscx-account]"))

  (test-equal "qif-split:parse-category Category/|miscx-category/miscx-class"
    '("Category" #f "" "miscx-category" #f "miscx-class")
    (qif-split:parse-category #f "Category/|miscx-category/miscx-class"))

  (test-equal "qif-split:parse-category Category/|[miscx-account]/miscx-class"
    '("Category" #f "" "miscx-account" #t "miscx-class")
    (qif-split:parse-category #f "Category/|[miscx-account]/miscx-class")))

(define (test-split-allocations)
  (define (allocate total allocations)
    (let ((xtn (make-qif-xtn))
          (default (make-qif-split)))
      (qif-split:set-amount! default total)
      (qif-xtn:set-default-split! xtn default)
      (qif-xtn:set-splits!
       xtn (map (lambda (item)
                  (let ((split (make-qif-split)))
                    ((if (eq? (car item) '%) qif-split:set-percentage! qif-split:set-amount!)
                     split (cdr item))
                    split))
                allocations))
      (and (qif-xtn:set-split-amounts!
            xtn (qif-parse:parse-numbers/format (qif-xtn:split-amounts xtn) 'decimal))
           (map qif-split:amount (qif-xtn:splits xtn)))))
  (test-equal "percentage allocations" '(60 40)
    (allocate "100" '((% . "60") (% . "40"))))
  (test-equal "mixed allocations with reversed explicit signs" '(-60 -40)
    (allocate "-100" '((% . "60") ($ . "40"))))
  (test-equal "declared total differs from allocations" #f
    (allocate "100" '(($ . "60") ($ . "30"))))
  (test-equal "percentage without a total" #f
    (allocate #f '((% . "100")))))

(define (test-amount-fields)
  (define (amounts xtn) (map qif-split:amount (qif-xtn:splits xtn)))
  (define* (parse fields #:key (type "Bank") (end "\n^\n") (get amounts))
    (let* ((file (make-qif-file))
           (port (mkstemp! (string-copy "qif-amounts-XXXXXX")))
           (path (port-filename port)))
      (dynamic-wind
        (lambda ()
          (format port "!Type:~a~%D12/31/2025~%PTest~%" type)
          (display fields port)
          (display end port)
          (close-port port))
        (lambda ()
          (and (null? (qif-file:read-file file path (make-ticker-map) #f))
               (null? (qif-file:parse-fields file #f))
               (get (car (qif-file:xtns file)))))
        (lambda () (delete-file path)))))
  (test-equal "late total must match splits" #f (parse "SFood\n$60\nSTravel\n$30\nT100"))
  (test-equal "late matching total" 100 (apply + (parse "SFood\n$60\nSTravel\n$40\nU100")))
  (test-equal "truncated total alone" #f (parse "T..."))
  (test-equal "complete U before truncated T" '(125/2) (parse "U62.50\nT..."))
  (test-equal "complete U after truncated T" '(125/2) (parse "T...\nU62.50"))
  (test-equal "trailing whitespace after a completed transaction" '(75)
    (parse "T75" #:end "\n^\n  \n"))
  (test-equal "unterminated final transaction" #f (parse "T75" #:end ""))
  (test-equal "unterminated transaction before a new section" #f
    (parse "T75" #:end "\n!Type:Cash\n"))
  (test-equal "transaction memo after a split" "receipt 482"
    (parse "T100\nSFood\n$100\nMreceipt 482"
           #:get (lambda (xtn) (qif-split:memo (qif-xtn:default-split xtn)))))
  (test-equal "new date without closing the previous transaction" #f
    (parse "T100\nD12/30/2025\nT75"))
  (test-equal "bank payment requires an amount" #f (parse "LFees"))
  (test-equal "explicit zero bank payment" '(0) (parse "T0"))
  (test-equal "negative split ratio" #f (parse "NStkSplit\nYExample\nQ-20" #:type "Invst"))
  (test-equal "purchase with negative quantity" #f
    (parse "NBuy\nYExample\nQ-4\nI25\nT100" #:type "Invst"))
  (test-equal "dividend without amount" #f
    (parse "NDiv\nYExample" #:type "Invst"))
  (test-equal "blank dividend amount" #f
    (parse "NDiv\nYExample\nT " #:type "Invst"))
  (test-equal "transferred dividend without amount" #f
    (parse "NDivX\nYExample\nL[Bank]" #:type "Invst"))
  (test-equal "explicit zero dividend" '(0)
    (parse "NDiv\nYExample\nT0" #:type "Invst"))
  (test-equal "trade without a share quantity" #f
    (parse "NBuy\nYExample\nI25\nT100" #:type "Invst"))
  (test-equal "transfer of four shares at 25 without a cash total" '(100)
    (parse "NShrsIn\nYExample\nQ4\nI25" #:type "Invst"))
  (test-equal "purchase without total" '(100)
    (parse "NBuy\nYExample\nQ4\nI25" #:type "Invst"))
  (test-equal "purchase with commission" '(102)
    (parse "NBuy\nYExample\nQ4\nI25\nO2" #:type "Invst"))
  (test-equal "sale with commission" '(24)
    (parse "NSell\nYExample\nQ1\nI25\nO1" #:type "Invst"))
  (test-equal "explicit total has precedence" '(98)
    (parse "NBuy\nYExample\nQ4\nI25\nT98" #:type "Invst"))
  (test-equal "unknown price and total" #f
    (parse "NBuy\nYExample\nQ4" #:type "Invst")))
