// @ts-check
// The SP-16 Tracker user manual (Starlight). Published to GitHub Pages by .github/workflows/pages.yml.
// Pages live in src/content/docs; the sidebar below is the single map of the manual — add new pages here.
import { defineConfig } from 'astro/config';
import starlight from '@astrojs/starlight';

const repo = 'https://github.com/adamcathersides/sp16-tracker';

export default defineConfig({
	site: 'https://adamcathersides.github.io',
	base: '/sp16-tracker',
	integrations: [
		starlight({
			title: 'SP-16 Tracker',
			description: 'A tracker-first firmware for the Pioneer TORAIZ SP-16, built on freesp16.',
			logo: {
				dark: './src/assets/logo/logo-dark.svg',
				light: './src/assets/logo/logo-light.svg',
				replacesTitle: true,
			},
			favicon: '/favicon.svg',
			social: [{ icon: 'github', label: 'GitHub repository', href: repo }],
			editLink: { baseUrl: `${repo}/edit/main/site/` },
			lastUpdated: true,
			customCss: ['./src/styles/sp16.css'],
			components: {
				Banner: './src/components/RepoBanner.astro',
			},
			sidebar: [
				{
					label: 'Start here',
					items: [
						{ label: 'Welcome', link: '/' },
						{ slug: 'start/install' },
						{
							label: 'Step-by-step guides',
							items: [
								{ slug: 'start/first-pattern' },
								{ slug: 'start/first-song' },
								{ slug: 'start/phrases' },
								{ slug: 'start/jam-live' },
							],
						},
						{ slug: 'start/links' },
					],
				},
				{
					label: 'The unit',
					items: [
						{ slug: 'unit/panel' },
						{ slug: 'unit/screen' },
						{ slug: 'unit/pads-and-lamps' },
						{ slug: 'unit/getting-around' },
						{ slug: 'unit/usb-keyboard' },
					],
				},
				{
					label: 'Concepts',
					items: [
						{ slug: 'concepts/song' },
						{ slug: 'concepts/cells' },
						{ slug: 'concepts/instruments' },
					],
				},
				{
					label: 'TRACKER',
					items: [
						{ slug: 'tracker', label: 'Overview' },
						{ slug: 'tracker/entering-notes' },
						{ slug: 'tracker/knobs' },
						{ slug: 'tracker/edit-and-follow' },
						{ slug: 'tracker/blocks' },
						{ slug: 'tracker/mutes' },
						{ slug: 'tracker/views' },
						{
							label: 'Pattern commands',
							items: [
								{ slug: 'tracker/commands', label: 'Overview' },
								{ slug: 'tracker/commands/notes-and-volume' },
								{ slug: 'tracker/commands/fx-column' },
							],
						},
					],
				},
				{
					label: 'Instruments',
					items: [
						{ slug: 'instruments', label: 'Overview' },
						{ slug: 'instruments/pool' },
						{ slug: 'instruments/loading' },
						{
							label: 'INSTRUMENT MENU',
							items: [
								{ slug: 'instruments/menu', label: 'Overview' },
								{ slug: 'instruments/playback' },
								{ slug: 'instruments/slices' },
								{ slug: 'instruments/envelope' },
								{ slug: 'instruments/fx-and-lfo' },
								{ slug: 'instruments/sampling' },
							],
						},
						{ slug: 'instruments/midi' },
						{ slug: 'instruments/phrases' },
					],
				},
				{
					label: 'LIVE',
					items: [{ slug: 'live', label: 'Overview' }, { slug: 'live/pads' }, { slug: 'live/queueing' }],
				},
				{
					label: 'ARRANGER',
					items: [
						{ slug: 'arranger', label: 'Overview' },
						{ slug: 'arranger/loop-and-jump' },
						{ slug: 'arranger/names-and-colours' },
						{ slug: 'arranger/render' },
					],
				},
				{
					label: 'Mixer',
					items: [{ slug: 'mixer', label: 'Overview' }, { slug: 'mixer/fx' }, { slug: 'mixer/xy-fx' }],
				},
				{
					label: 'Network',
					items: [
						{ slug: 'network', label: 'Overview' },
						{ slug: 'network/ssh' },
						{
							label: 'Network audio (RTP)',
							items: [
								{ slug: 'network/audio', label: 'Overview' },
								{ slug: 'network/audio/pipewire' },
								{ slug: 'network/audio/troubleshooting' },
							],
						},
						{
							label: 'Web display',
							items: [
								{ slug: 'network/web', label: 'Overview' },
								{ slug: 'network/web/listen' },
								{ slug: 'network/web/panel' },
								{ slug: 'network/web/frame-rate' },
							],
						},
						{ slug: 'network/cpu' },
					],
				},
				{
					label: 'Desktop app',
					items: [{ slug: 'desktop', label: 'Overview' }, { slug: 'desktop/keys' }],
				},
				{
					label: 'Reference',
					items: [
						{ slug: 'reference/quick' },
						{ slug: 'reference/limitations' },
						{ label: 'Releases ↗', link: `${repo}/releases`, attrs: { target: '_blank' } },
					],
				},
			],
		}),
	],
});
