PKG_CONFIG_LIBDIR := /usr/lib/pkgconfig:/lib/pkgconfig:/usr/lib/x86_64-linux-gnu/pkgconfig:$(PKG_CONFIG_LIBDIR)
MACHINE = $(shell $(CC) -dumpmachine)
SUBDIRS := $(dir $(wildcard test_*/))
OBJDIR = ../output/$(MACHINE)
COVERDIR = $(OBJDIR)/coverage
COVERREPORT = report
TEST_ROOTFS_DIR = /tmp/test_tr181-syslog
TEST_MODS = $(notdir $(wildcard common/mod-*))
ODLDIR = odl
OVERWRITE_ODL = $(ODLDIR)/tr181-syslog-overwrite.odl

run: $(TEST_ROOTFS_DIR)/ $(TEST_MODS) $(OVERWRITE_ODL) | $(COVERDIR)/
	@for dir in $(SUBDIRS); do make -C $$dir $@  || exit -1; done
	@rm -rf $(COVERDIR)/test_* $(COVERDIR)/common_functions*

clean:
	rm -rf $(COVERDIR)
	rm -rf $(COVERDIR)/$(COVERREPORT)
	find .. -name "run_test" -delete

coverage: $(COVERDIR)/$(COVERREPORT)/
	@cd $(COVERDIR) && \
	for i in $$(find . -type f -iname "*.o" ! -iname "*mock_*.o"); do \
		gcov -c -b -f --long-file-names --preserve-paths $$i > /dev/null; \
    	done
	@cd $(COVERDIR) && for i in $$(find . -name "*.h.gcov"); do rm $$i > /dev/null; done
	cd $(COVERDIR) && gcovr -k -p -r ../../.. -s -g --html --html-details -o ./$(COVERREPORT)/index.html
	cd $(COVERDIR) && gcovr -k -p -r ../../.. -s -g | tee ./$(COVERREPORT)/gcovr_summary.txt
	@echo "html: file://$(abspath $(COVERDIR)/$(COVERREPORT)/index.html)"

.PHONY: run clean coverage


$(OBJDIR) $(COVERDIR)/ $(COVERDIR)/$(COVERREPORT)/:
	mkdir -p $@


$(TEST_ROOTFS_DIR)/:
	rm -rf $@
	mkdir -p $(TEST_ROOTFS_DIR)/etc/syslog-ng.d/
	cp -r common/etc $(TEST_ROOTFS_DIR)/

# TEST_ROOTFS_DIR is set as PHONY so that it is forcably rebuild every test run
.PHONY: $(TEST_ROOTFS_DIR)/


$(OVERWRITE_ODL):$(ODLDIR)/%.odl: $(ODLDIR)/%.tmpl.odl
	sed "s:___MOD_DIR___:$(realpath $(COVERDIR)):" $< >$@

$(TEST_MODS): | $(OBJDIR)
	make -C common/$@
.PHONY: $(TEST_MODS)
