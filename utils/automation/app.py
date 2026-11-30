from flask import Flask

app = Flask(__name__)

@app.route("/")
def home():
    return "<h1>Fossology</h1><p>Project deployed successfully.</p>"
