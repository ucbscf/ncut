#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <limits.h>
#include <string.h>
#include <sys/types.h>

#include "lf.h"

#define VERSION "1.2"

#define COLUMN  1
#define FIELD   2
#define LIN     3

static char memmsg[] = "Error: couldn't get memory.\n";
static char valmsg[] =
  "Error: starting value must be less than finish value.\n";
static char nummsg[] = "Error: numbers must be greater than zero.\n";
static char *argv0;

static struct ITEM *getitem (char *str, int type, char *sepnow);
static char *listarg (char **argv, int *i);
static FILE *spool (FILE *in);

int
main (int argc, char **argv)
{
  int i, j, k, first, nf, type, nfiles, tflag = 0, Tflag = 0,
    pflag = 0, pass, inc, inc_all, strt;
  size_t bufsize = 0;
  ssize_t l;
  struct LINE *linehead = NULL, *linenow = NULL;
  struct ITEM *lineitem, *colitem;
  int *argind;
  int reread = 0, status = 0;
  char valid;
  char *sepnow = " ";
  char fsep = '\t';
  char *buf = NULL;
  FILE *fp;

  argv0 = argv[0];
  i = inc_all = 1;
  nfiles = 0;
  if ((argind = malloc ((argc + 1) * sizeof (*argind))) == NULL)
    {
      fprintf (stderr, "(%s)%s", argv0, memmsg);
      exit (1);
    }
  while (i < argc)
    {
      if (argv[i][0] == '-')
	goto doopt;
      argind[nfiles++] = i;
      i++;
      continue;

    doopt:
      valid = 1;
      if (argv[i][1] == 0)	/* signal stdin if - given without arg */
	argind[nfiles++] = -1;
      else if (argv[i][1] == 's')	/* output separator */
	sepnow = argv[i] + 2;
      else if (argv[i][1] == 'b')	/* buffer size: accepted but ignored */
	;
      else if (argv[i][1] == 't')
	{			/* input separator (defaults to tab) */
	  tflag = 1;
	  if (argv[i][2])
	    fsep = argv[i][2];
	}
      else if (argv[i][1] == 'p')	/* pass lines with no input sep to stdout */
	pflag = 1;
      else if (argv[i][1] == 'T')	/* keep tab chars in line */
	Tflag = 1;
      else if (strcmp (argv[i], "-V") == 0
	       || strcmp (argv[i], "--version") == 0)
	{
	  printf ("ncut %s\n", VERSION);
	  if (fflush (stdout) != 0)
	    {
	      fprintf (stderr, "(%s)Error: can't write output.\n", argv0);
	      exit (1);
	    }
	  exit (0);
	}
      else if (argv[i][1] == 'i')
	{			/* increment for line requests */
	  inc = atoi (argv[i] + 2);
	  if (inc <= 0)
	    {
	      fprintf (stderr, "(%s)increment must be positive\n", argv0);
	      exit (1);
	    }
	  lineitem = linenow ? linenow->itemhead : NULL;
	  if (lineitem != NULL)
	    {
	      while (lineitem->next != NULL)
		lineitem = lineitem->next;
	      lineitem->inc = inc;
	    }
	  else
	    inc_all = inc;
	}
      else
	{			/* process line, column and field requests */
	  if (linehead == NULL)
	    {
	      if ((linenow = linehead =
		   (struct LINE *) calloc (1, (unsigned)
					   sizeof (struct LINE))) == 0)
		{
		  fprintf (stderr, "(%s)%s", argv[0], memmsg);
		  exit (1);
		}
	      linenow->head = NULL;
	    }

	  if (argv[i][1] == 'l')
	    {
	      if (linenow->head)
		{
		  if ((linenow = linenow->next =
		       (struct LINE *) calloc (1, (unsigned)
					       sizeof (struct LINE))) == 0)
		    {
		      fprintf (stderr, "(%s)%s", argv[0], memmsg);
		      exit (1);
		    }
		}
	      lineitem = linenow->itemhead;
	      if (lineitem != NULL)
		{		/* get to end of line requests */
		  while (lineitem->next != NULL)
		    lineitem = lineitem->next;
		  lineitem->next =
		    getitem (listarg (argv, &i), LIN, (char *) NULL);
		}
	      else		/* set up linked list */
		linenow->itemhead =
		  getitem (listarg (argv, &i), LIN, (char *) NULL);
	    }

	  else if (argv[i][1] == 'c' || argv[i][1] == 'f')
	    {
	      type = argv[i][1] == 'c' ? COLUMN : FIELD;
	      colitem = linenow->head;
	      if (colitem != NULL)
		{
		  while (colitem->next != NULL)
		    colitem = colitem->next;
		  colitem = colitem->next =
		    getitem (listarg (argv, &i), type, sepnow);
		}
	      else
		colitem = linenow->head =
		  getitem (listarg (argv, &i), type, sepnow);
	      colitem->type = type;
	      colitem->sep = sepnow;
	    }
	  else
	    valid = 0;
	}

      if (!valid)
	{
	  fprintf (stderr, "(%s) %s unknown option.\n", argv[0], argv[i]);
	  status = 1;
	}
      i++;
    }

#ifdef DEBUG
  linenow = linehead;
  i = 1;
  while (linenow != NULL)
    {
      fprintf (stderr, "Request %d:\n", i++);
      lineitem = linenow->itemhead;
      while (lineitem != NULL)
	{
	  fprintf (stderr, "start: %d  finish: %d\n",
		   lineitem->start, lineitem->finish);
	  lineitem = lineitem->next;
	}
      colitem = linenow->head;
      while (colitem != NULL)
	{
	  fprintf (stderr, "%c  start: %d finish %d\n",
		   colitem->type == COLUMN ? 'c' : 'f',
		   colitem->start, colitem->finish);
	  colitem = colitem->next;
	}
      linenow = linenow->next;
    }
#endif

  if (linehead == NULL)		/* no requests: print every line */
    {
      linehead = (struct LINE *) calloc (1, sizeof (struct LINE));
      if (linehead == NULL)
	{
	  fprintf (stderr, "(%s)%s", argv0, memmsg);
	  exit (1);
	}
    }

  linenow = linehead;		/* check for valid requests */
  while (linenow != NULL)
    {
      lineitem = linenow->itemhead;
      while (lineitem != NULL)
	{
	  if (lineitem->start > lineitem->finish)
	    {
	      fprintf (stderr, "(%s)%s", argv[0], valmsg);
	      exit (1);
	    }
	  lineitem->sep = NULL;
	  if (lineitem->next != NULL)	/* mark cases that don't need rewind */
	    {
	      if (lineitem->next->start > lineitem->finish)
		lineitem->sep = (char *) 1;
	      else
		reread = 1;
	    }
	  lineitem = lineitem->next;
	}
      if (linenow->next != NULL)
	reread = 1;
      colitem = linenow->head;
      while (colitem != NULL)
	{
	  if (colitem->start > colitem->finish)
	    {
	      fprintf (stderr, "(%s)%s", argv[0], valmsg);
	      exit (1);
	    }
	  colitem = colitem->next;
	}
      linenow = linenow->next;
    }

  if (nfiles == 0)
    {				/* signal stdin if no files given */
      nfiles = 1;
      argind[0] = -1;
    }

  for (i = 0; i < nfiles; i++)
    {
      if (argind[i] == -1)
	fp = stdin;
      else if ((fp = fopen (argv[argind[i]], "r")) == NULL)
	{
	  fprintf (stderr, "(%s)can't open %s\n", argv[0], argv[argind[i]]);
	  status = 1;
	  continue;
	}
      if (reread && fseek (fp, 0L, SEEK_CUR) != 0)
	fp = spool (fp);	/* can't rewind a pipe */
      linenow = linehead;
      k = 0;			/* k is the current line number */
      while (linenow != NULL)
	{
	  lineitem = linenow->itemhead;
	  if (lineitem)
	    {
	      strt = lineitem->start;
	      inc = lineitem->inc ? lineitem->inc : inc_all;
	    }
	  else
	    inc = inc_all;
	nextline:
	  while ((l = getline (&buf, &bufsize, fp)) > 0)
	    {
	      /* make sure every line ends in a newline, overwriting the null
		 if necessary; buf is not used as a string after this */
	      if (buf[l - 1] != '\n')
		buf[l++] = '\n';
	      pass = 0;
	      k++;
	      /* check to see if the line should be processed - either no line 
	         requests are given, or this line is within the range of the 
	         current request */
	      if (lineitem == NULL ||
		  ((k >= lineitem->start && k <= lineitem->finish)
		   && !((k - strt) % inc)))
		{
		  colitem = linenow->head;
		  if (colitem == NULL)
		    {		/* with no colitem, print everything */
		      fwrite (buf, 1, l - 1, stdout);
		    }
		  while (colitem != NULL)
		    {
		      if (colitem->type == COLUMN)
			{
			  j = colitem->finish < l - 1 ? colitem->finish : l - 1;
			  if (j >= colitem->start)
			    fwrite (buf + colitem->start - 1, 1,
				    j - colitem->start + 1, stdout);
			  if (colitem->sep != 0)
			    /* don't print the separator at the end of a line */
			    if (colitem->next)
			      fputs (colitem->sep, stdout);
			}
		      else if (colitem->type == FIELD)
			{
			  nf = 1;
			  if (tflag)
			    {	/* look for input separator */
			      if (pflag && !pass)
				{
				  for (j = 0; j < l; j++)
				    if (buf[j] == fsep)
				      break;
				  if (j >= l)
				    {
				      fwrite (buf, 1, l - 1, stdout);
				      pass = 1;
				    }
				}
			      if (!pass)
				{	/* at least one separator found */
				  j = 0;
				  while (nf < colitem->start && j < l)
				    {
				      while (buf[j++] != fsep && j < l);
				      nf++;
				    }
				  while (nf <= colitem->finish && j < l)
				    {
				      first = j;
				      while (buf[j] != fsep && j < l - 1)
					j++;
				      fwrite (buf + first, 1, j - first, stdout);
				      if (Tflag && buf[j] == fsep)
					putchar (fsep);
				      if (colitem->sep != 0)
					if ((nf < colitem->finish
					     && j < l - 1) || colitem->next)
					  fputs (colitem->sep, stdout);
				      j++;
				      nf++;
				    }
				}
			    }
			  else
			    {	/* default - fields sep. by white space */
			      for (j = 0; j < l && isspace ((unsigned char) buf[j]); j++);
			      while (nf < colitem->start && j < l)
				{
				  while (!isspace ((unsigned char) buf[j++]));
				  for (; j < l && isspace ((unsigned char) buf[j]); j++);
				  nf++;
				}
			      while (nf <= colitem->finish && j < l)
				{
				  first = j;
				  while (!isspace ((unsigned char) buf[j]))
				    j++;
				  fwrite (buf + first, 1, j - first, stdout);
				  if (colitem->sep != 0)
				    if ((nf < colitem->finish
					 && j < l - 1) || colitem->next)
				      fputs (colitem->sep, stdout);
				  while (j < l && isspace ((unsigned char) buf[j]))
				    j++;
				  nf++;
				}
			    }
			}
		      colitem = colitem->next;
		    }
		  putchar ('\n');
		}		/* end of processing for this line */
	      if (lineitem == NULL)
		continue;
	      if (k >= lineitem->finish)
		{		/* past the current line request */
		  if (!lineitem->sep && lineitem->next)
		    {
		      rewind (fp);
		      k = 0;
		    }
		  lineitem = lineitem->next;
		  if (lineitem)
		    {
		      strt = lineitem->start;
		      inc = lineitem->inc ? lineitem->inc : inc_all;
		    }
		  else
		    inc = inc_all;
		}
	      if (lineitem == NULL)
		break;
	    }			/* end of fgets loop */
	  if (l < 0 && !feof (fp))
	    {
	      fprintf (stderr, "(%s)Error: can't read input.\n", argv0);
	      status = 1;
	      break;
	    }
	  /* end of file was reached before the end of the current request.
	     requests that don't need a rewind are past the end too; start
	     over for the first one that does */
	  while (lineitem != NULL && lineitem->sep)
	    lineitem = lineitem->next;
	  if (lineitem != NULL && (lineitem = lineitem->next) != NULL)
	    {
	      strt = lineitem->start;
	      inc = lineitem->inc ? lineitem->inc : inc_all;
	      rewind (fp);
	      k = 0;
	      goto nextline;
	    }
	  linenow = linenow->next;
	  if (linenow != NULL)
	    {
	      rewind (fp);
	      k = 0;
	    }
	}			/* end of linenow loop */
      if (fp != stdin)
	fclose (fp);
    }				/* end of i (nfiles) loop */
  if (fflush (stdout) != 0 || ferror (stdout))
    {
      fprintf (stderr, "(%s)Error: can't write output.\n", argv0);
      status = 1;
    }
  exit (status);
}

/* copy an unseekable stream to a temporary file so that it can be reread */
static FILE *
spool (FILE *in)
{
  char block[BUFSIZ];
  size_t n;
  FILE *out = tmpfile ();

  if (out != NULL)
    while ((n = fread (block, 1, sizeof (block), in)) > 0)
      if (fwrite (block, 1, n, out) != n)
	break;
  if (out == NULL || ferror (in) || ferror (out) || fflush (out) != 0)
    {
      fprintf (stderr, "(%s)Error: can't make temporary copy of input.\n",
	       argv0);
      exit (1);
    }
  if (in != stdin)
    fclose (in);
  rewind (out);
  return (out);
}

/* return the list given with option argv[*i], or in the argument after it */
static char *
listarg (char **argv, int *i)
{
  char *opt = argv[*i];
  char *list = opt[2] ? opt + 2 : argv[++*i];

  if (list == NULL || *list == 0)
    {
      fprintf (stderr, "(%s)Error: -%c requires a list.\n", argv0, opt[1]);
      exit (1);
    }
  return (list);
}

static struct ITEM *
getitem (char *str, int type, char *sepnow)
{
  int i, j;
  struct ITEM *newitem;
  char schar;

  i = j = 0;

  if (!*str)
    return (NULL);		/* terminates recursive calls */

  if ((newitem =
       (struct ITEM *) calloc (1, (unsigned) sizeof (struct ITEM))) == 0)
    {
      fprintf (stderr, "(%s)%s", argv0, memmsg);
      exit (1);
    }

  newitem->next = NULL;
  newitem->type = type;
  newitem->inc = 0;
  if (type != LIN)
    newitem->sep = sepnow;

  while (isdigit ((unsigned char) str[i]))
    i++;			/* advance to end of first number */

  if (str[i] == ' ' || str[i] == 0)
    {				/* single number request */
      str[i] = 0;
      newitem->start = newitem->finish = atoi (str + j);
      if (newitem->start <= 0)
	{
	  fprintf (stderr, "(%s)%s", argv0, nummsg);
	  exit (1);
	}
    }

  else if (str[i] == '-')
    {				/* dash list */
      str[i++] = 0;		/* terminate for atoi */
      newitem->start = atoi (str + j);
      if (newitem->start <= 0)
	{
	  fprintf (stderr, "(%s)%s", argv0, nummsg);
	  exit (1);
	}
      j = i;			/* find what's next */
      schar = str[i];
      if (schar == 0 || schar == ',')	/* n- type request */
	newitem->finish = INT_MAX;
      else if (isdigit ((unsigned char) str[i]))
	{			/* n-m type request */
	  while (isdigit ((unsigned char) str[i]))
	    i++;
	  schar = str[i];
	  str[i] = 0;
	  newitem->finish = atoi (str + j);
	}
      if (!schar);
      /* for a comma list after a dash list, call getitem recursively */
      else if (schar == ',')
	newitem->next = getitem (str + ++i, type, sepnow);
      else
	{
	  fprintf (stderr, "(%s)Error: illegal range list.\n", argv0);
	  exit (1);
	}

    }

  else if (str[i] == ',')
    {				/* call getitem recursively */
      str[i] = 0;
      newitem->start = newitem->finish = atoi (str + j);
      if (newitem->start <= 0)
	{
	  fprintf (stderr, "(%s)%s", argv0, nummsg);
	  exit (1);
	}
      newitem->next = getitem (str + ++i, type, sepnow);
    }

  else
    {
      fprintf (stderr, "(%s)Error: illegal list.\n", argv0);
      exit (1);
    }

  return (newitem);
}
