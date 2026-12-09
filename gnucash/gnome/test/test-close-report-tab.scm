;; Load as config-user.scm in a disposable GnuCash profile with a test book.
(use-modules (system foreign) (gnucash report))

(define (native name result args)
  (pointer->procedure result (dynamic-func name (dynamic-link)) args))
(define get-window (native "gnc_ui_get_main_window" '* (list '*)))
(define current-page (native "gnc_main_window_get_current_page" '* (list '*)))
(define report-page (native "gnc_plugin_page_report_new" '* (list int)))
(define open-page (native "gnc_main_window_open_page" void (list '* '*)))
(define close-page (native "gnc_main_window_close_page" void (list '*)))
(define schedule (native "g_timeout_add" unsigned-int (list unsigned-int '* '*)))
(define shutdown (native "gnc_shutdown" void (list int)))
(define guid "05c5689053c4475e93fbebc27929e497")
(define rendered 0)

(gnc:define-report
 'version 1 'name "Report tab close test" 'report-guid guid
 'renderer (lambda (report)
             (set! rendered (1+ rendered))
             (close-page (current-page (get-window %null-pointer)))
             (gnc:make-html-document)))

(define (start data)
  (let ((window (get-window %null-pointer)))
    (if (or (null-pointer? window) (null-pointer? (current-page window)))
        1
        (begin
          ;; Close the first page before its focus idle, then close during rendering.
          (let ((page (report-page (gnc:make-report guid))))
            (open-page window page)
            (close-page page))
          (open-page window (report-page (gnc:make-report guid)))
          0))))

(define main-depth (native "g_main_depth" int '()))
(define (verify data)
  (if (or (zero? rendered) (> (main-depth) 1))
      1
      (begin
        (when (= rendered 1)
          (display "Closed queued and rendering report tabs\n")
          (force-output))
        (shutdown (if (= rendered 1) 0 1))
        0)))

(define start-callback (procedure->pointer int start (list '*)))
(define verify-callback (procedure->pointer int verify (list '*)))
(schedule 500 start-callback %null-pointer)
(schedule 500 verify-callback %null-pointer)
