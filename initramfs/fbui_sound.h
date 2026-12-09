/* Copyright (C) 2026 Chokri Hammedi (blue0x1) <https://github.com/blue0x1> */
/*
 * Sound effects for the games (fbui_games.h): a small synthesizer mixed in a
 * thread and written straight to the kernel's ALSA device (/dev/snd/pcm*p,
 * HDMI on the PS4), without alsa-lib. No music, only short effects. Nothing
 * happens when there is no sound device; the device is opened the first time
 * a game makes a sound, and closed when fbui exits.
 */
#include <sound/asound.h>

#define SND_RATE 48000
#define SND_PERIOD 512
#define SND_VOICES 32

enum { W_SQUARE, W_TRI, W_SINE, W_NOISE, W_SAW };

struct voice {
	int on, wave;
	float freq, k;		/* frequency, and its change per sample (slide) */
	float phase, duty, vol;
	int delay, t, len, att;
	unsigned lfsr;
	float hold, lp;		/* noise: held value, low-pass state */
};

static struct voice voices[SND_VOICES];
static pthread_mutex_t snd_mx = PTHREAD_MUTEX_INITIALIZER;
static int snd_fd = -1, snd_state;	/* 0 not tried, 1 running, -1 no sound */
static float snd_master = 0.40f;

static void snd_mask_all(struct snd_pcm_hw_params *p)
{
	memset(p, 0, sizeof(*p));
	for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_MASK - SNDRV_PCM_HW_PARAM_FIRST_MASK; i++)
		memset(p->masks[i].bits, 0xff, sizeof(p->masks[i].bits));
	for (int i = 0; i <= SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL; i++) {
		p->intervals[i].min = 0;
		p->intervals[i].max = ~0u;
	}
	p->rmask = ~0u;
	p->info = ~0u;
}

static void snd_mask_one(struct snd_pcm_hw_params *p, int n, unsigned v)
{
	struct snd_mask *m = &p->masks[n - SNDRV_PCM_HW_PARAM_FIRST_MASK];

	memset(m->bits, 0, sizeof(m->bits));
	m->bits[v >> 5] = 1u << (v & 31);
}

static void snd_int(struct snd_pcm_hw_params *p, int n, unsigned lo, unsigned hi)
{
	struct snd_interval *i = &p->intervals[n - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];

	i->min = lo;
	i->max = hi;
	i->integer = 1;
}

/* Opens one playback device for 48 kHz, 16-bit stereo. */
static int snd_open_dev(const char *path)
{
	struct snd_pcm_hw_params hp;
	int fd = open(path, O_RDWR | O_CLOEXEC | O_NONBLOCK);

	if (fd < 0)
		return -1;
	/* blocking writes from here on */
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) & ~O_NONBLOCK);
	snd_mask_all(&hp);
	snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
	snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
	snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_SAMPLE_BITS, 16, 16);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_FRAME_BITS, 32, 32);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_RATE, SND_RATE, SND_RATE);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, SND_PERIOD, SND_PERIOD);
	snd_int(&hp, SNDRV_PCM_HW_PARAM_PERIODS, 4, 4);
	if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hp) < 0) {
		/* let the driver pick the period and buffer sizes */
		snd_mask_all(&hp);
		snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
		snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
		snd_mask_one(&hp, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
		snd_int(&hp, SNDRV_PCM_HW_PARAM_CHANNELS, 2, 2);
		snd_int(&hp, SNDRV_PCM_HW_PARAM_RATE, SND_RATE, SND_RATE);
		snd_int(&hp, SNDRV_PCM_HW_PARAM_BUFFER_SIZE, 1024, 8192);
		if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &hp) < 0) {
			close(fd);
			return -1;
		}
	}
	/* default software settings: start at once, stop and restart on an underrun */
	if (ioctl(fd, SNDRV_PCM_IOCTL_PREPARE) < 0) {
		close(fd);
		return -1;
	}
	return fd;
}

/* Is the screen on HDMI pin k of this card connected? -1: unknown. */
static int snd_eld_present(int card, int k)
{
	char path[64], line[128];
	int n = 0;

	for (int codec = 0; codec < 4; codec++)
		for (int pin = 0; pin < 8; pin++) {
			FILE *f;

			snprintf(path, sizeof(path), "/proc/asound/card%d/eld#%d.%d", card, codec, pin);
			if (!(f = fopen(path, "r")))
				continue;
			if (n++ == k) {
				int present = 0;

				while (fgets(line, sizeof(line), f))
					if (!strncmp(line, "monitor_present", 15))
						present = atoi(line + 15 + strspn(line + 15, " \t"));
				fclose(f);
				return present;
			}
			fclose(f);
		}
	return -1;
}

static int snd_open(void)
{
	char path[64];

	/* An HDMI output with a screen on it first, then any device that opens. */
	for (int pass = 0; pass < 2; pass++)
		for (int card = 0; card < 4; card++) {
			int hdmi = 0;

			for (int dev = 0; dev < 16; dev++) {
				snprintf(path, sizeof(path), "/dev/snd/pcmC%dD%dp", card, dev);
				if (access(path, F_OK))
					continue;
				int k = dev >= 3 ? hdmi++ : -1, ok = pass || (k >= 0 && snd_eld_present(card, k) == 1);

				if (!ok)
					continue;
				int fd = snd_open_dev(path);

				if (fd >= 0) {
					klogf("sound: %s", path);
					return fd;
				}
			}
		}
	return -1;
}

static float snd_sample(struct voice *v)
{
	float s;

	switch (v->wave) {
	case W_SQUARE: s = v->phase < v->duty ? 1 : -1; break;
	case W_TRI: s = v->phase < 0.5f ? 4 * v->phase - 1 : 3 - 4 * v->phase; break;
	case W_SINE: s = sinf(v->phase * 6.2831853f); break;
	case W_SAW: s = 2 * v->phase - 1; break;
	default:		/* noise: new random value at each step of "freq" */
		s = v->hold;
		break;
	}
	v->phase += v->freq / SND_RATE;
	if (v->phase >= 1) {
		v->phase -= (int)v->phase;
		if (v->wave == W_NOISE) {
			v->lfsr ^= v->lfsr << 13;
			v->lfsr ^= v->lfsr >> 17;
			v->lfsr ^= v->lfsr << 5;
			v->hold = (v->lfsr & 0xffff) / 32768.0f - 1;
		}
	}
	if (v->wave == W_NOISE) {
		v->lp += (s - v->lp) * 0.5f;
		s = v->lp;
	}
	v->freq *= v->k;
	return s;
}

/* Mixes n stereo frames of all playing voices into buf. */
static void snd_mix(int16_t *buf, int n)
{
	pthread_mutex_lock(&snd_mx);
	for (int i = 0; i < n; i++) {
		float m = 0;

		for (int j = 0; j < SND_VOICES; j++) {
			struct voice *v = &voices[j];

			if (!v->on)
				continue;
			if (v->delay > 0) {
				v->delay--;
				continue;
			}
			float e = v->t < v->att ? (float)v->t / v->att : 1 - (float)(v->t - v->att) / (v->len - v->att);

			m += snd_sample(v) * v->vol * e * e;
			if (++v->t >= v->len)
				v->on = 0;
		}
		m *= snd_master;
		m = tanhf(m);	/* soft limit */
		buf[2 * i] = buf[2 * i + 1] = (int16_t)(m * 30000);
	}
	pthread_mutex_unlock(&snd_mx);
}

static void *snd_thread(void *arg)
{
	static int16_t buf[SND_PERIOD * 2];

	(void)arg;
	for (;;) {
		snd_mix(buf, SND_PERIOD);
		struct snd_xferi x = { 0, buf, SND_PERIOD };

		if (ioctl(snd_fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) < 0) {
			if (errno == EPIPE || errno == ESTRPIPE) {
				ioctl(snd_fd, SNDRV_PCM_IOCTL_PREPARE);
				continue;
			}
			if (errno != EINTR && errno != EAGAIN) {
				snd_state = -1;
				close(snd_fd);
				snd_fd = -1;
				return NULL;
			}
		}
	}
	return NULL;
}

static int snd_ready(void)
{
	pthread_t th;

	if (snd_state)
		return snd_state > 0;
	snd_state = -1;
	if (getenv("FBUI_NOSOUND"))
		return 0;
	snd_fd = snd_open();
	if (snd_fd < 0) {
		klogf("sound: no playback device");
		return 0;
	}
	if (pthread_create(&th, NULL, snd_thread, NULL)) {
		close(snd_fd);
		snd_fd = -1;
		return 0;
	}
	pthread_detach(th);
	snd_state = 1;
	return 1;
}

/* One tone: wave, start and end frequency (Hz), length (s), volume (0..1),
 * start delay (s). Square waves use duty 0.5 unless set with tone_duty(). */
static float tone_duty_next = 0.5f;

static void tone(int wave, float f0, float f1, float len, float vol, float delay)
{
	if (!snd_ready() || len <= 0)
		return;
	pthread_mutex_lock(&snd_mx);
	struct voice *v = NULL;

	for (int j = 0; j < SND_VOICES && !v; j++)
		if (!voices[j].on)
			v = &voices[j];
	if (!v) {		/* all busy: take the one nearest its end */
		v = &voices[0];
		for (int j = 1; j < SND_VOICES; j++)
			if (voices[j].len - voices[j].t < v->len - v->t)
				v = &voices[j];
	}
	memset(v, 0, sizeof(*v));
	v->wave = wave;
	v->freq = f0;
	v->len = (int)(len * SND_RATE);
	v->k = powf(f1 / f0, 1.0f / v->len);
	v->vol = vol;
	v->duty = tone_duty_next;
	v->delay = (int)(delay * SND_RATE);
	v->att = wave == W_NOISE ? 24 : 96;
	if (v->att >= v->len)
		v->att = v->len / 4 + 1;
	v->lfsr = 0x9e3779b9u ^ (unsigned)rand();
	v->on = 1;
	pthread_mutex_unlock(&snd_mx);
	tone_duty_next = 0.5f;
}

/* Notes in a row (Hz, 0 = rest), each `step` s apart and `len` s long. */
static void notes(int wave, const float *f, int n, float step, float len, float vol)
{
	for (int i = 0; i < n; i++)
		if (f[i] > 0)
			tone(wave, f[i], f[i], len, vol, i * step);
}

/* ---- the sounds ----------------------------------------------------------- */

static void sfx_blip(float f, float vol)		/* menu move, small hits */
{
	tone(W_SQUARE, f, f, 0.05f, vol, 0);
}

static void sfx_click(void)				/* wooden piece on a board */
{
	tone(W_NOISE, 5200, 2400, 0.025f, 0.5f, 0);
	tone(W_SINE, 210, 90, 0.07f, 0.8f, 0);
}

static void sfx_boom(float size)			/* 0.3 small .. 1 big */
{
	tone(W_NOISE, 1800 * (1.3f - size * 0.5f), 120, 0.25f + 0.55f * size, 0.55f + 0.35f * size, 0);
	tone(W_SINE, 110, 38, 0.2f + 0.3f * size, 0.6f * size, 0);
}

static void sfx_win(void)
{
	static const float f[] = { 523.3f, 659.3f, 784.0f, 1046.5f, 0, 1046.5f };

	notes(W_SQUARE, f, 6, 0.09f, 0.14f, 0.35f);
	notes(W_TRI, f, 6, 0.09f, 0.16f, 0.4f);
}

static void sfx_lose(void)
{
	static const float f[] = { 392.0f, 329.6f, 261.6f };

	notes(W_TRI, f, 3, 0.16f, 0.2f, 0.5f);
	tone(W_SQUARE, 196, 110, 0.55f, 0.25f, 0.48f);
}

static void sfx_chime(float f)				/* something done right */
{
	tone(W_SINE, f, f, 0.35f, 0.45f, 0);
	tone(W_SINE, f * 1.5f, f * 1.5f, 0.3f, 0.3f, 0.07f);
}

static void sfx_buzz(void)				/* not allowed / wrong */
{
	tone_duty_next = 0.25f;
	tone(W_SQUARE, 150, 140, 0.16f, 0.3f, 0);
}
