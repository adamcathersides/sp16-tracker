# Licensing

deck comes out of freesp16 (its `base`, `hal` and `platform` layers, with their history) and keeps freesp16's dual
licence for now. You can choose either licence:

1. **GNU Affero General Public License, version 3 only (AGPL-3.0-only)**, the text in [LICENSE](LICENSE). An app
   that links deck (statically, as deck builds) is a combined work: distributing it, or letting people use a modified
   version over a network, means offering its complete source code under the same licence.
2. **Commercial licence**, sold by the copyright holder, for apps that cannot meet the AGPL's terms (closed source,
   preinstalled on hardware, combined with proprietary code). Write to technopop86@protonmail.com.

Whether deck moves to a permissive licence (MIT, like the plug-in SDK) so that third-party apps of any licence can use
it is an open decision of the copyright holder; it needs the agreement of every contributor whose code is in deck's
history (`git shortlog -sne`).

Third-party components keep their own licences: Catch2 (BSL-1.0, tests only) in
[`third_party/catch2`](third_party/catch2/LICENSE.txt). deck takes permissive dependencies only.
