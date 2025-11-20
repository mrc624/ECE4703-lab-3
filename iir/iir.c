#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>

#include <jack/jack.h>

#include "fdacoefs.h"

#define NUM_SECTIONS ((MWSPT_NSEC - 1) / 2)


// don't forget to include the matlab coefficients ..

// You need to implement a cascade soluition
// Here is a sample data structure to store the
// coefficients and taps of a single transpose-form
// cascade section. Refer also to the examples
// discussed in class on how you would use
// this structure

typedef struct cascadestate {
  float s[2];   // state
  float b[3];   // nominator coeff  b0 b1 b2
  float a[2];   // denominator coeff   a1 a2
} cascadestate_t;

float random_half_range() {
  return ((float)rand() / RAND_MAX)*20.0f - 10.0f;
}

cascadestate_t stages[MWSPT_NSEC];

void createcascade(float b0, float b1, float b2, float a1, float a2, cascadestate_t *p) {
  p->b[0] = b0;
  p->b[1] = b1;
  p->b[2] = b2;
  p->a[0] = a1;
  p->a[1] = a2;
  p->s[0] = p->s[1] = 0.0f;
}

float calculate_transpose_filter(float x, cascadestate_t *state)
{
  float v = x - (state->s[0] * state->a[0]) - (state->s[1] * state->a[1]);
  float y = (v * state->b[0]) + (state->s[0] * state->b[1]) + (state->s[1] * state->b[2]);
  state->s[1] = state->s[0];
  state->s[0] = v;
  return y;
}

void initcascade()
{
  int j = 0;

  for (int i = 0; i < MWSPT_NSEC - 1; i += 2) {
    float gain = NUM[i][0]; 

    float b0 = NUM[i+1][0];
    float b1 = NUM[i+1][1];
    float b2 = NUM[i+1][2]; 

    b0 = gain * b0;
    b1 = gain * b1;
    b2 = gain * b2;

    float a1 = DEN[i+1][1];
    float a2 = DEN[i+1][2];

    createcascade(b0, b1, b2, a1, a2, &stages[j]);
    j++;
  }
  
  if (MWSPT_NSEC > 0) {
    float global_num_gain = NUM[MWSPT_NSEC-1][0];
    if (NUM_SECTIONS > 0) {
      stages[0].b[0] *= global_num_gain;
      stages[0].b[1] *= global_num_gain;
      stages[0].b[2] *= global_num_gain;
    }
  }
}

float transposefilter(float in) {
  float out = in;
  for (int i = 0; i < NUM_SECTIONS; i++) {
    out = calculate_transpose_filter(out, &stages[i]);
  }
  return out;
}

jack_port_t *input_port_left;
jack_port_t *output_port_left;
jack_port_t *input_port_right;
jack_port_t *output_port_right;
jack_client_t *client;

void fill_input(jack_default_audio_sample_t* in, jack_nframes_t nframes)
{
  for (int i = 0; i < nframes; i++)
  {
    in[i] = random_half_range();
  }
}

int processSample (jack_nframes_t nframes, void *arg) {
  jack_default_audio_sample_t *in, *out;
  int i;

  // the left channel goes through the IIR filter
  in = jack_port_get_buffer (input_port_left, nframes);
  fill_input(in, nframes);
  out = jack_port_get_buffer (output_port_left, nframes);
  for (i=0; i<nframes; i++) {
    out[i] = transposefilter(in[i]);
  }

  // the right channel gets passed from input to output
  in = jack_port_get_buffer (input_port_right, nframes);
  fill_input(in, nframes);
  out = jack_port_get_buffer (output_port_right, nframes);
  memcpy (out, in, sizeof (jack_default_audio_sample_t) * nframes);  

  return 0;
}

void jack_shutdown (void *arg) {
  exit (1);
}

int main (int argc, char *argv[]) {
  const char **ports;
  const char *client_name = "simple";
  const char *server_name = NULL;
  jack_options_t options = JackNullOption;
  jack_status_t status;

  initcascade();

  client = jack_client_open (client_name, options, &status, server_name);
  if (client == NULL) {
    fprintf (stderr, "jack_client_open() failed, status = 0x%2.0x\n", status);
    if (status & JackServerFailed) {
      fprintf (stderr, "Unable to connect to JACK server\n");
    }
    exit (1);
  }
  if (status & JackServerStarted) {
    fprintf (stderr, "JACK server started\n");
  }
  if (status & JackNameNotUnique) {
    client_name = jack_get_client_name(client);
    fprintf (stderr, "unique name `%s' assigned\n", client_name);
  }

  jack_set_process_callback (client, processSample, 0);
  jack_on_shutdown (client, jack_shutdown, 0);

  printf ("engine sample rate: %" PRIu32 "\n", jack_get_sample_rate (client));

  input_port_left = jack_port_register (client, "input_left",
                                   JACK_DEFAULT_AUDIO_TYPE,
                                   JackPortIsInput, 0);
  output_port_left = jack_port_register (client, "output_left",
                                    JACK_DEFAULT_AUDIO_TYPE,
                                    JackPortIsOutput, 0);
  input_port_right = jack_port_register (client, "input_right",
                                   JACK_DEFAULT_AUDIO_TYPE,
                                   JackPortIsInput, 0);
  output_port_right = jack_port_register (client, "output_right",
                                    JACK_DEFAULT_AUDIO_TYPE,
                                    JackPortIsOutput, 0);

  if ((input_port_left == NULL) || (output_port_left == NULL) ||
      (input_port_right == NULL) || (output_port_right == NULL)) {
    fprintf(stderr, "no more JACK ports available\n");
    exit (1);
  }

  if (jack_activate (client)) {
    fprintf (stderr, "cannot activate client");
    exit (1);
  }

  while (1)
    sleep(10);

  jack_client_close (client);
  
  exit (0);
}
