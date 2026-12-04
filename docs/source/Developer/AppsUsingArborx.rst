Applications using ArborX
=========================
.. note::

   If you don't see your application here, please let ArborX developers know.

.. raw:: html

   <div class="application-filters">
     <input id="application-search" class="application-search" type="search" placeholder="Search applications" aria-label="Search applications" aria-controls="applications-list">
     <label>Filter by area
       <select id="application-area-filter"><option value="">All areas</option></select>
     </label>
     <label>Filter by status
       <select id="application-status-filter"><option value="">All statuses</option></select>
     </label>
   </div>
   <p id="application-result-count" class="application-result-count" aria-live="polite"></p>

.. csv-table::
   :name: applications-list
   :header: "Application", "Area", "Institution", "Website", "Status", "Contact Name", "Contact Email", "Artifacts"

   "4C", "Multiphysics; Finite Elements; Particle Methods", "Technical University of Munich", "https://github.com/4C-multiphysics/4C", "Production", "Matthias Mayr", "matthias.mayr@unibw.de", "`docs <https://4c-multiphysics.github.io/4C/documentation/installation/installation.html>`__"
   "Adamantine", "Materials & Manufacturing", "ORNL", "https://github.com/adamantine-sim/adamantine", "Production", "Bruno Turcksin", "turcksinbr@ornl.gov", "`paper  <https://joss.theoj.org/papers/10.21105/joss.07017>`__"
   "ALEGRA", "Multiphysics; Finite Elements; Plasma Physics & MHD", "SNL", "https://www.sandia.gov/alegra/", "Experimental", "Tim Fuller", "tjfulle@sandia.gov", ""
   "BeamMe", "Finite Elements", "University of the Bundeswehr Munich and Technical University of Munich", "https://github.com/beamme-py/beamme", "Experimental", "Mathias Mayr", "matthias.mayr@unibw.de", ""
   "Cabana", "Particle Methods", "ORNL", "https://github.com/ECP-copa/Cabana", "Production", "Sam Reeve", "reevest@ornl.gov", "`paper  <https://doi.org/10.21105/joss.04115>`__"
   "Compadre", "Linear Algebra & Solvers; Particle Methods", "SNL", "https://github.com/sandialabs/compadre", "Experimental", "Paul Kuberry", "pakuber@sandia.gov", ""
   "cpp_ParticleCode", "Particle Methods; Atmospheric Science", "SNL", "https://github.com/mschmidt271/cpp_particleCode", "Experimental", "Michael Schmidt", "mjschm@sandia.gov", ""
   "DataTransferKit", "Multiphysics; Meshing", "ORNL", "https://github.com/ORNL-CEES/DataTransferKit", "Archived", "Stuart Slattery", "slatterysr@ornl.gov", ""
   "deal.II", "Finite Elements", "", "https://github.com/dealii/dealii", "Production", "Wolfgang Bangerth", "bangerth@colostate.edu", "`paper (v9.2) <https://doi.org/10.1515/jnma-2021-0081>`__; `paper (v9.8) <https://doi.org/10.1515/jnma-2026-0118>`__"
   "HACC/CosmoTools", "Astrophysics", "ANL", "https://cpac.hep.anl.gov/projects/hacc", "Production", "Nicholas Frontiere", "nfrontiere@anl.gov", "`paper  <https://doi.org/10.3847/1538-4365/aca58d>`__"
   "Halyard", "Meshing", "ORNL", "private", "Production", "Sam Reeve", "reevest@ornl.gov", ""
   "lgtrk", "Meshing", "SNL", "https://github.com/sandialabs/lgrtk", "Production", "Alejandro Mota", "amota@sandia.gov", ""
   "MeltPoolDG", "Materials & Manufacturing", "Technical University of Munich", "https://github.com/MeltPoolDG/MeltPoolDG", "Experimental", "Magdalena Schreter-Fleischhacker", "magdalena.schreter@tum.de", ""
   "MORIS", "Multiphysics; Finite Elements; Optimization & Design", "UC Boulder", "https://github.com/kkmaute/moris", "Experimental", "Kurt Maute", "maute@colorado.edu", ""
   "Mundy", "Multibody Dynamics", "Flatiron Institute", "https://github.com/MundyRepo/MuNDy", "Experimental", "Bryce Palmer", "palmerb4@wit.edu", "`docs <https://github.com/MundyRepo/MuNDy>`__"
   "NimbleSM", "Finite Elements; Computational Mechanics", "SNL", "https://github.com/NimbleSM/NimbleSM", "Production", "Reese Jones", "rjones@sandia.gov", "`report  <https://doi.org/10.2172/1833788>`__"
   "Pacman", "Meshing", "Safran", "https://gitlab.com/drti/pacman", "Production", "Ramzi Messahel", "ramzi.messahel@safrangroup.com", "`docs <https://muscat.readthedocs.io/en/2.6.0/rstFiles/ExternalTools/PacmanInterface.html>`__"
   "Picasso", "Particle Methods; Multiphysics; Plasma Physics & MHD", "ORNL", "https://github.com/picassodev/picasso", "Production", "Sam Reeve", "reevest@ornl.gov", ""
   "PicassoMPM", "Particle Methods; Materials & Manufacturing", "ORNL", "(not publicly available)", "Production", "Sam Reeve", "reevest@ornl.gov", "`report <https://mfix.netl.doe.gov/wp-content/uploads/2023/08/picassompm.pdf#page=5>`__"
   "Plato Analyze", "Finite Elements; Multiphysics; Optimization & Design", "SNL", "https://github.com/sandialabs/platoanalyze", "Experimental", "", "", ""
   "Plato Engine", "Optimization & Design", "SNL", "https://github.com/sandialabs/platoengine", "Experimental", "", "", ""
   "STK mesh", "Meshing", "SNL", "https://trilinos.github.io/stk.html", "Experimental", "Alan Williams", "william@sandia.gov", "`manual <https://trilinos.github.io/pdfs/STKManual_2024-07-12-final.pdf#page=167>`__"
   "TIOGA", "Meshing", "", "https://github.com/kynema/tioga", "Experimental", "Jon Rood", "jon.rood@nlr.gov", ""
   "Vertex-CFD", "Computational Fluid Dynamics; Multiphysics; Plasma Physics & MHD; Fusion Energy", "ORNL", "private", "Experimental", "Marco Delchini", "delchinimg@ornl.gov", ""

Status values:

- Production: runs science or engineering problems using ArborX.
- Experimental: ArborX is integrated but is not used for actual runs.
- Evaluation: the project is considering ArborX but has made no firm decision.
- Archived: the project is no longer actively maintained.
