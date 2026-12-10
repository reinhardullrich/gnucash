(use-modules (gnucash engine))
(use-modules (gnucash app-utils))
(use-modules (srfi srfi-64))
(use-modules (tests srfi64-extras))
(use-modules (gnucash qif-import))
(use-modules (gnucash string))
(use-modules (tests test-engine-extras))

(define (run-test)
  (test-runner-factory gnc:test-runner)
  (test-begin "test-qif-merge-groups")
  (test-gnc:account-tree-get-transactions)
  (test-gnc:account-tree-find-duplicates)
  (test-stock-split-import)
  (test-end "test-qif-merge-groups"))

;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;
;; qif-merge-groups.scm
;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;;

(define (teardown)
  (gnc-clear-current-session))

(define (test-gnc:account-tree-get-transactions)
  (define gnc:account-tree-get-transactions
    (@@ (gnucash qif-import) gnc:account-tree-get-transactions))

  (test-group-with-cleanup "test-gnc:account-tree-get-transactions"
    (create-test-data)

    (test-equal "gnc:account-tree-get-transactions"
      59
      (length
       (gnc:account-tree-get-transactions (gnc-get-current-root-account))))

    (teardown)))

(define (test-gnc:account-tree-find-duplicates)
  (define gnc:account-tree-find-duplicates
    (@@ (gnucash qif-import) gnc:account-tree-find-duplicates))
  (define new-structure
    (list "Root" (list (cons 'type ACCT-TYPE-ASSET))
          (list "Asset"
                (list "Bank")
                (list "Wallet")
                (list "Income" (list (cons 'type ACCT-TYPE-INCOME)))
                (list "Expenses" (list (cons 'type ACCT-TYPE-EXPENSE))))))

  (test-group-with-cleanup "test-gnc:account-tree-find-duplicates"
    (let* ((env (create-test-env))
           (old-alist (create-test-data))
           (old-root (assoc-ref old-alist "Root"))
           (old-bank (assoc-ref old-alist "Bank"))
           (old-expenses (assoc-ref old-alist "Expenses"))
           (old-wallet (assoc-ref old-alist "Wallet"))
           (new-alist (env-create-account-structure-alist env new-structure))
           (new-root (assoc-ref new-alist "Root"))
           (new-bank (assoc-ref new-alist "Bank"))
           (new-expenses (assoc-ref new-alist "Expenses"))
           (new-wallet (assoc-ref new-alist "Wallet")))

      ;; the following are the qif-transactions:
      (define new-txn1 (env-transfer env 01 01 1970 new-bank new-expenses 5))

      ;; note the old-book txn is dated 14.02.1971; the new-book dated
      ;; 20.02.1971 will match because it's less than 1wk away. note
      ;; the old-book txn is a multisplit, but it will still match
      ;; because the bank value is -100.
      (define new-txn2 (env-transfer env 20 02 1971 new-bank new-expenses 100))
      ;; old-book txn dated 13.02.1971 will also match above txn
      (define old-txn2 (env-transfer env 13 02 1971 old-bank old-expenses 100))

      ;; the following imported txn will not match an existing
      ;; txn because the date difference from 14.02.1971 is > 1 week
      (define new-txn3 (env-transfer env 22 02 1971 new-bank new-expenses 100))

      (let ((matches (gnc:account-tree-find-duplicates old-root new-root #f)))
        (test-equal "test-gnc:account-tree-find-duplicates - 2 txns matched"
          2
          (length matches))

        (display "before pruning\n")
        (test-equal "test-gnc:account-tree-find-duplicates - 1st txn matches 1"
          1
          (length (assoc-ref matches new-txn1)))

        (test-equal "test-gnc:account-tree-find-duplicates - 2nd txn matches 2"
          2
          (length (assoc-ref matches new-txn2)))

        (test-equal "test-gnc:account-tree-find-duplicates - 3rd txn matches none"
          #f
          (assoc-ref matches new-txn3))

        (test-assert "mark the new-txn2, 1st match as duplicate"
          (set-cdr! (car (assoc-ref matches new-txn2)) #t))

        (test-assert "gnc:prune-matching-transactions completed"
          (gnc:prune-matching-transactions matches)))

      (let ((matches (gnc:account-tree-find-duplicates old-root new-root #f)))

        (display "after pruning:\n")
        (test-equal "test-gnc:account-tree-find-duplicates - 1st txn matches 1"
          1
          (length (assoc-ref matches new-txn1)))

        (test-equal "test-gnc:account-tree-find-duplicates - 2nd txn destroyed"
          #f
          (assoc-ref matches new-txn2))))

    (teardown)))



(define (test-stock-split-import)
  (let* ((book (gnc-get-current-book))
         (root (gnc-get-current-root-account))
         (table (gnc-commodity-table-get-table book))
         (eur (gnc-commodity-table-lookup table "CURRENCY" "EUR"))
         (stocks (make-hash-table)))
    (hash-set! stocks "Example" (gnc-commodity-table-insert table
      (gnc-commodity-new book "Example" "NASDAQ" "EX" "" 10000)))
    (define* (convert records #:optional (header "!Account\nNBroker\nTInvst\n^\n!Type:Invst\n"))
      (let* ((file (make-qif-file))
             (port (mkstemp! (string-copy "qif-investment-XXXXXX")))
             (path (port-filename port))
             (accts (make-hash-table))
             (categories (make-hash-table))
             (memos (make-hash-table)))
        (dynamic-wind
          (lambda ()
            (display header port)
            (display records port)
            (close-port port))
          (lambda ()
            (and (null? (qif-file:read-file file path (make-ticker-map) #f))
                 (null? (qif-file:parse-fields file #f))
                 (begin
                   (qif-dialog:make-account-display (list file) accts '())
                   (qif-dialog:make-category-display (list file) categories '())
                   (qif-dialog:make-memo-display (list file) memos '())
                   (qif-import:qif-to-gnc (list file) accts categories memos stocks
                                          (gnc-commodity-get-printname eur) #\n #f))))
          (lambda () (delete-file path)))))
    (let ((fee-root (convert "D12/20/2025\nPFee\nT-12\nLBank\n^\nD12/21/2025\nPFee\nT-12\nLBank\n^\n"
                             "!Account\nNBank\nTBank\n^\n!Type:Bank\n")))
      (test-equal "fees in a category named after the bank reduce its balance" -24
        (xaccAccountGetBalance (gnc-account-lookup-by-name fee-root "Bank")))
      (qif-import:qif-to-gnc-undo fee-root))
    (test-equal "reject a reverse split smaller than the account's share precision" 'share-precision
      (convert (string-append "D12/15/2025\nNBuy\nYExample\nQ0.0001\nT10\n^\n"
                              "D12/20/2025\nNStkSplit\nYExample\nQ5\n^\n")))
    (let ((buy "D12/15/2025\nNBuy\nYExample\nQ4\nI25\nT100\n^\n")
          (split "D12/20/2025\nNStkSplit\nYExample\nQ20\n^\n"))
      (let* ((quotes "!Type:Prices\n\"EX\",71,\"12/30/2025\"\n^\n")
             (pricedb (gnc-pricedb-get-db book))
             (count-before (gnc-pricedb-get-num-prices pricedb))
             (staged (convert (string-append buy quotes))))
        (test-equal "preview leaves the price database untouched" count-before
          (gnc-pricedb-get-num-prices pricedb))
        (qif-import:qif-to-gnc-undo staged)
        (test-equal "cancel preserves the original prices" count-before
          (gnc-pricedb-get-num-prices pricedb))
        (gnc:account-tree-catenate-and-merge root (convert (string-append buy quotes)))
        (test-equal "apply records the purchase price and the historical quote"
          (+ 2 count-before) (gnc-pricedb-get-num-prices pricedb)))
      (gnc:account-tree-catenate-and-merge root (convert split))
      (test-equal "2-for-1 on four previously imported shares" 8
        (xaccAccountGetBalance (gnc-account-lookup-by-name root "Example")))
      (test-equal "purchase smaller than the stock account precision" 'share-precision
        (convert "D12/21/2025\nNBuy\nYExample\nQ0.00001\nI100000\nT1\n^\n"))
      (gnc:account-tree-catenate-and-merge root
        (convert "D12/22/2025\nNDiv\nYExample\nT98\nO2\n^\n"))
      (test-assert "a dividend fee does not generate an imbalance account"
        (null? (gnc-account-lookup-by-name root "Imbalance-EUR")))
      (test-equal "unrepresentable unsplit cash amount" 'split-amount
        (convert "D12/21/2025\nNBuy\nYExample\nQ1\nT0.004\n^\n")))
    (teardown)))
