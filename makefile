include makefile.inc

NOW = $(shell date +"%Y-%m-%d(%H:%M:%S %z)")

# Extra destination directories
PKGDIR = ./output/$(MACHINE)/pkg/

define create_changelog
	@$(ECHO) "Update changelog"
	mv CHANGELOG.md CHANGELOG.md.bak
	head -n 9 CHANGELOG.md.bak > CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(ECHO) "## Release $(VERSION) - $(NOW)" >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	$(GIT) log --pretty=format:"- %s" $$($(GIT) describe --tags | grep -v "merge" | cut -d'-' -f1)..HEAD  >> CHANGELOG.md
	$(ECHO) "" >> CHANGELOG.md
	tail -n +10 CHANGELOG.md.bak >> CHANGELOG.md
	rm CHANGELOG.md.bak
endef

# targets
all:
	$(MAKE) -C src all

clean:
	$(MAKE) -C src clean

install: all
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT).odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT).odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_destination.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_destination.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_filter.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_filter.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_local.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_local.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_mqtt.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_mqtt.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_logger.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_logger.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_remote.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_remote.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_source.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_source.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_template.odl $(DEST)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_template.odl
	$(INSTALL) -d -m 0755 $(DEST)$(BINDIR)
	ln -sfr $(DEST)$(BINDIR)/amxrt $(DEST)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -d -m 0755 $(DEST)$(PROCMONDIR)
	ln -sfr $(DEST)$(INITDIR)/$(COMPONENT) $(DEST)$(PROCMONDIR)/$(COMPONENT)
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/$(COMPONENT).so $(DEST)/usr/lib/amx/$(COMPONENT)/$(COMPONENT).so
	$(INSTALL) -D -p -m 0755 scripts/$(COMPONENT).sh $(DEST)$(INITDIR)/$(COMPONENT)

package: all
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT).odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT).odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_destination.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_destination.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_filter.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_filter.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_local.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_local.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_mqtt.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_mqtt.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_logger.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_logger.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_remote.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_remote.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_source.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_source.odl
	$(INSTALL) -D -p -m 0644 odl/$(COMPONENT)_definition_template.odl $(PKGDIR)/etc/amx/$(COMPONENT)/$(COMPONENT)_definition_template.odl
	$(INSTALL) -d -m 0755 $(PKGDIR)$(BINDIR)
	ln -sfr $(PKGDIR)$(BINDIR)/amxrt $(PKGDIR)$(BINDIR)/$(COMPONENT)
	$(INSTALL) -d -m 0755 $(PKGDIR)$(PROCMONDIR)
	ln -sfr $(PKGDIR)$(INITDIR)/$(COMPONENT) $(PKGDIR)$(PROCMONDIR)/$(COMPONENT)
	$(INSTALL) -D -p -m 0644 output/$(MACHINE)/$(COMPONENT).so $(PKGDIR)/usr/lib/amx/$(COMPONENT)/$(COMPONENT).so
	$(INSTALL) -D -p -m 0755 scripts/$(COMPONENT).sh $(PKGDIR)$(INITDIR)/$(COMPONENT)
	cd $(PKGDIR) && $(TAR) -czvf ../$(COMPONENT)-$(VERSION).tar.gz .
	cp $(PKGDIR)../$(COMPONENT)-$(VERSION).tar.gz .
	make -C packages

changelog:
	$(call create_changelog)

doc:
	$(eval ODLFILES += odl/$(COMPONENT).odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_destination.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_filter.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_local.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_mqtt.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_logger.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_remote.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_source.odl)
	$(eval ODLFILES += odl/$(COMPONENT)_definition_template.odl)

	mkdir -p output/xml
	mkdir -p output/html
	mkdir -p output/confluence
	amxo-cg -Gxml,output/xml/$(COMPONENT).xml $(or $(ODLFILES), "")
	amxo-xml-to -x html -o output-dir=output/html -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml
	amxo-xml-to -x confluence -o output-dir=output/confluence -o title="$(COMPONENT)" -o version=$(VERSION) -o sub-title="Datamodel reference" output/xml/*.xml

test:
	$(MAKE) -C test run
	$(MAKE) -C test coverage

.PHONY: all clean changelog install package doc test