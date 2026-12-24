# how to turn on accounts

you do this one time. it takes maybe half an hour.

## 1. make the project
- go to supabase.com, make a free account and click "new project"
- choose a region close to you. keep the database password for yourself, the game doesn't need it

## 2. make the table
- open "sql editor" on the left
- open the file `setup.sql` (in this folder), copy everything, paste it there and click "run"
- it should say "success"

## 3. connect an email service
supabase can't send your codes without this on a new free project.
- make a free account at an email service, for example brevo.com
- there, add and confirm the email address that sends the codes
- there, find the "smtp" page: it shows a server, a port, a login and a key
- in supabase: "authentication" > "emails" > "smtp settings". turn on "custom smtp" and fill these in

## 4. write the code email
in supabase: "authentication" > "emails" > "templates". change **both** of these: "confirm sign up" and "magic link or otp".
- subject: `your pixel inferno code`
- text:

```html
<h2>pixel inferno</h2>
<p>your code: <b>{{ .Token }}</b></p>
<p>you didn't ask for it? then ignore this email.</p>
```

## 5. give claude two things
- the "project url" (like `https://abcdefgh.supabase.co`)
- the "publishable key" (it starts with `sb_publishable_`)

both are on the "connect" page of your project. they are made to be public.

**never** share these, not even with claude: the "secret" key (`sb_secret_...`), the "service_role" key, the database password and the smtp key.

## good to know
- a free project goes to sleep when nobody uses it for some days. you can wake it up on supabase.com
- before many people play: write a short privacy text (you store emails and worlds)
