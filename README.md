Members: Dawit Kasy, Hayden Ward, and Thomas Mitropoulos

Contributions:
Thomas: mkfs_qfs.c, list_information.c, and read_file.c
Dawit: write_file.c and delete_file.c
Hayden: undelete_file.c and check_qfs.c

When can undelete be trusted: 
Undelete can be trusted only when the file is known to have occupied consecutive blocks and those blocks have not been 
reused or overwritten since deletion; the filesystem checks only that the guessed run is currently free, not that it was the 
original chain. Files written to a freshly formatted image are contiguous with this lowest-numbered-first allocator, but 
deletions can leave gaps that cause later files to be fragmented, so undelete can succeed and still recover incorrect data.

No extra credit tier was attempted

Everything appears to work as exepcted.

CSC310 — OPERATING SYSTEMS
AI Usage Statement
Complete and submit this form with every assignment, alongside your code.
This statement is graded as its own component of the assignment, independent of whether your code works (see the rubric on page 2). Full policy details are in the course's AI Usage and Accountability Policy document.
Part 1 — Submission Information

Assignment	csc310-qfs-t-assignment.


Part 2 — Build & Verification Acknowledgements
Folder Naming	☐  I confirm my submitted files are in a folder named with my QU shortname.

Makefile	☐  I confirm a Makefile was created for this submission and that I tested it (a clean make build succeeds).
Valgrind Result	Choose an item.


Part 3 — AI Usage Statement
AI Involvement Level	Substantial (AI drafted significant portions).

What I Verified Myself	All AI generated code was verified by us. We ran our program through valgring to check for and memory leaks and didn't find anything


What I'm Least Confident About	none — confident in the full submission.


